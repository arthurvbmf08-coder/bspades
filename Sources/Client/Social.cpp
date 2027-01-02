#include <Core/FileManager.h>
#include "Social.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <functional>
#include <mutex>
#include <random>
#include <thread>

#include <curl/curl.h>

#include <Core/Bitmap.h>
#include <Core/Debug.h>
#include <Core/SdlFileStream.h>

#include "Account.h"
#include "AccountConfig.h"
#include "Net.h"

namespace spades {
	namespace client {
		namespace social {
			namespace {
				using Clock = std::chrono::steady_clock;

				// Sem sinal por este tempo, o jogador conta como offline.
				const long long onlineWindowMs = 90 * 1000;

				std::mutex stateMutex;
				State state;
				std::atomic<long long> clockOffset{0};

				long long LocalNow() {
					return std::chrono::duration_cast<std::chrono::milliseconds>(
					         std::chrono::system_clock::now().time_since_epoch())
					  .count();
				}

				template <class F> void Publish(F change) {
					std::lock_guard<std::mutex> lock(stateMutex);
					change(state);
					state.revision++;
				}

				// -- thread de rede --

				class Worker {
					std::mutex mutex;
					std::condition_variable wake;
					std::deque<std::function<void()>> jobs;
					bool stopping = false;
					std::thread thread;

					void Run() {
						for (;;) {
							std::function<void()> job;
							{
								std::unique_lock<std::mutex> lock(mutex);
								wake.wait(lock, [this] { return stopping || !jobs.empty(); });
								if (stopping)
									return;
								job = std::move(jobs.front());
								jobs.pop_front();
							}
							try {
								job();
							} catch (const std::exception& ex) {
								const std::string what = ex.what();
								SPLog("Social: %s", what.c_str());
								Publish([&](State& s) {
									s.error = what;
									s.searching = false;
								});
							}
						}
					}

				public:
					Worker() : thread([this] { Run(); }) {}
					~Worker() {
						{
							std::lock_guard<std::mutex> lock(mutex);
							stopping = true;
						}
						wake.notify_one();
						thread.join();
					}
					void Post(std::function<void()> job) {
						{
							std::lock_guard<std::mutex> lock(mutex);
							if (jobs.size() >= 32)
								return; // sem rede: não acumula sem limite
							jobs.push_back(std::move(job));
						}
						wake.notify_one();
					}
				};

				void Post(std::function<void()> job) {
					static Worker worker;
					worker.Post(std::move(job));
				}

				// -- banco --

				std::string Escape(const std::string& s) {
					char* e = curl_easy_escape(nullptr, s.c_str(), static_cast<int>(s.size()));
					std::string out = e ? e : "";
					curl_free(e);
					return out;
				}

				Json::Value Db(const char* method, const std::string& path,
				               const Json::Value& body = Json::Value()) {
					const account::Token token = account::GetToken();
					std::string text;
					if (std::string(method) != "GET" && std::string(method) != "DELETE") {
						Json::FastWriter writer;
						text = writer.write(body);
					}
					return net::Request(method,
					                    std::string(BSPADES_FIREBASE_DB_URL) + "/" + path +
					                      ".json?auth=" + token.idToken,
					                    text, "application/json");
				}

				Json::Value ServerTime() {
					Json::Value v(Json::objectValue);
					v[".sv"] = "timestamp";
					return v;
				}

				std::string Str(const Json::Value& v, const char* key) {
					return v.isObject() && v[key].isString() ? v[key].asString() : "";
				}
				long long Num(const Json::Value& v, const char* key) {
					return v.isObject() && v[key].isNumeric()
					         ? static_cast<long long>(v[key].asDouble())
					         : 0;
				}

				// O que vem da rede é escrito por outras pessoas: corta tamanho e caracteres
				// de controle antes de chegar à tela.
				std::string Clean(const std::string& s, size_t max) {
					std::string out;
					for (unsigned char c : s) {
						if (c < 0x20 || c == 0x7f)
							continue;
						if (out.size() >= max && (c & 0xC0) != 0x80)
							break;
						out += static_cast<char>(c);
					}
					return out;
				}

				// Só os ids que o Firebase gera: um id estranho não vira caminho no banco.
				bool IsUid(const std::string& s) {
					return !s.empty() && s.size() <= 128 &&
					       std::all_of(s.begin(), s.end(), [](unsigned char c) {
						       return std::isalnum(c) || c == '-' || c == '_';
					       });
				}

				// Perfis são grandes (foto): guarda por 2 minutos.
				struct Cached {
					Profile profile;
					Clock::time_point at;
				};
				std::map<std::string, Cached> profileCache; // só a thread de rede

				bool Flag(const std::string& path); // definida adiante

				Profile FetchProfile(const std::string& uid, bool fresh = false) {
					if (!IsUid(uid))
						return Profile();
					const auto it = profileCache.find(uid);
					if (!fresh && it != profileCache.end() &&
					    Clock::now() - it->second.at < std::chrono::minutes(2))
						return it->second.profile;

					const Json::Value v = Db("GET", "profiles/" + uid);
					Profile p;
					if (v.isObject()) {
						p.uid = uid;
						p.name = Clean(Str(v, "name"), 32);
						p.tag = Clean(Str(v, "tag"), 5);
						p.bio = Clean(Str(v, "bio"), maxBioLength * 4);
						p.avatar = Str(v, "avatar");
						if (p.avatar.size() != static_cast<size_t>(avatarSize * avatarSize * 4))
							p.avatar.clear();
						p.lastSeen = Num(v, "lastSeen");
						const Json::Value& stats = v["stats"];
						if (stats.isObject())
							for (const std::string& key : stats.getMemberNames())
								if (stats[key].isNumeric() && stats[key].asDouble() > 0)
									p.stats[key] = static_cast<uint64_t>(stats[key].asDouble());
					}
					p.admin = !p.uid.empty() && Flag("admins/" + uid);
					profileCache[uid] = {p, Clock::now()};
					return p;
				}

				std::string NameKey(const std::string& nickname) {
					std::string lower = nickname;
					for (char& c : lower)
						if (static_cast<unsigned char>(c) < 0x80)
							c = static_cast<char>(std::tolower((unsigned char)c));
					return EncodeKey(lower);
				}

				// -- tarefas (thread de rede) --

				std::string ClaimTag(const std::string& uid) {
					std::mt19937 random(std::random_device{}());
					for (int attempt = 0; attempt < 40; attempt++) {
						// 4 dígitos; só passa a 5 se estiverem quase todos ocupados
						const int digits = attempt < 30 ? 4 : 5;
						std::string tag = std::to_string(random() % (digits == 4 ? 10000 : 100000));
						tag.insert(0, digits - tag.size(), '0');
						try {
							Db("PUT", "tags/" + tag, Json::Value(uid)); // as regras negam se já tem dono
							return tag;
						} catch (const net::HttpError& ex) {
							if (ex.code != 401 && ex.code != 403)
								throw;
						}
					}
					throw std::runtime_error("no free tag");
				}

				// Garante o perfil público e a TAG, e mantém o apelido na busca.
				void EnsureProfile(const std::string& uid, const std::string& nickname) {
					Profile me = FetchProfile(uid, true);
					Json::Value patch(Json::objectValue);
					if (me.tag.empty()) {
						me.tag = ClaimTag(uid);
						patch["tag"] = me.tag;
					}
					if (me.name != nickname) {
						if (!me.name.empty())
							Db("DELETE", "names/" + Escape(NameKey(me.name)) + "/" + uid);
						me.name = nickname;
						patch["name"] = nickname;
					}
					patch["lastSeen"] = ServerTime();
					Db("PATCH", "profiles/" + uid, patch);
					Db("PUT", "names/" + Escape(NameKey(nickname)) + "/" + uid, Json::Value(true));
					me.uid = uid;
					profileCache.erase(uid);
					Publish([&](State& s) { s.me = me; });
				}

				// true se o nó existir como true; sem permissão conta como false
				bool Flag(const std::string& path) {
					try {
						const Json::Value v = Db("GET", path);
						return v.isBool() && v.asBool();
					} catch (const net::HttpError&) {
						return false;
					}
				}

				void Heartbeat(const std::string& uid, const Presence& presence) {
					const bool banned = Flag("banned/" + uid), admin = Flag("admins/" + uid);
					Publish([&](State& s) {
						s.banned = banned;
						s.admin = admin;
					});
					if (banned)
						return;
					if (FileManager::FileExists("MyStats.flag")) {
						try {
							// só cria: uma marca existente não pode ser regravada
							if (Db("GET", "flags/" + uid).isNull())
								Db("PUT", "flags/" + uid, ServerTime());
						} catch (const net::HttpError&) {
						}
					}
					Json::Value status(Json::objectValue);
					status["at"] = ServerTime();
					status["server"] = presence.server;
					status["serverName"] = presence.serverName;
					status["protocol"] = presence.protocol;
					const long long before = LocalNow();
					const Json::Value reply = Db("PUT", "status/" + uid, status);
					if (Num(reply, "at"))
						clockOffset = Num(reply, "at") - (before + LocalNow()) / 2;
					Db("PUT", "profiles/" + uid + "/lastSeen", ServerTime());

					if (!presence.server.empty() && presence.playerId >= 0) {
						Json::Value entry(Json::objectValue);
						entry["at"] = ServerTime();
						entry["id"] = presence.playerId;
						entry["name"] = presence.playerName;
						Db("PUT", "ingame/" + Escape(EncodeKey(presence.server)) + "/" + uid, entry);
					}
				}

				void LeaveServer(const std::string& uid, const std::string& server) {
					Db("DELETE", "ingame/" + Escape(EncodeKey(server)) + "/" + uid);
				}

				void FetchPeers(const std::string& uid, const std::string& server) {
					if (Snapshot().banned)
						return;
					const Json::Value all = Db("GET", "ingame/" + Escape(EncodeKey(server)));
					std::map<int, Peer> peers;
					std::map<int, long long> seen;
					if (all.isObject()) {
						for (const std::string& other : all.getMemberNames()) {
							const Json::Value& e = all[other];
							const long long at = Num(e, "at");
							const int id = static_cast<int>(Num(e, "id"));
							if (other == uid || ServerNow() - at > onlineWindowMs || at < seen[id])
								continue;
							const Profile p = FetchProfile(other);
							if (p.tag.empty())
								continue;
							seen[id] = at;
							peers[id] = {other, Str(e, "name"), p.tag, p.stats, p.admin};
						}
					}
					Publish([&](State& s) { s.peers = peers; });
				}

				void FetchFriends(const std::string& uid) {
					if (Snapshot().banned)
						return;
					std::vector<Friend> friends;
					const Json::Value list = Db("GET", "friends/" + uid);
					if (list.isObject()) {
						for (const std::string& other : list.getMemberNames()) {
							Friend f;
							f.profile = FetchProfile(other);
							if (f.profile.uid.empty())
								continue;
							try {
								const Json::Value status = Db("GET", "status/" + other);
								const long long at = Num(status, "at");
								f.online = at && ServerNow() - at <= onlineWindowMs;
								f.profile.lastSeen = std::max(f.profile.lastSeen, at);
								if (f.online) {
									f.server = Str(status, "server");
									f.serverName = Clean(Str(status, "serverName"), 64);
									f.protocol = static_cast<int>(Num(status, "protocol"));
								}
							} catch (const net::HttpError&) {
								// a amizade foi desfeita do outro lado agora há pouco
							}
							friends.push_back(f);
						}
					}
					std::sort(friends.begin(), friends.end(), [](const Friend& a, const Friend& b) {
						return a.online != b.online ? a.online : a.profile.name < b.profile.name;
					});

					std::vector<Profile> requests;
					const Json::Value incoming = Db("GET", "requests/" + uid);
					if (incoming.isObject()) {
						for (const std::string& other : incoming.getMemberNames()) {
							const Profile p = FetchProfile(other);
							if (!p.uid.empty())
								requests.push_back(p);
						}
					}
					std::vector<Profile> flagged;
					if (Snapshot().admin) {
						try {
							const Json::Value marks = Db("GET", "flags");
							if (marks.isObject())
								for (const std::string& other : marks.getMemberNames()) {
									const Profile p = FetchProfile(other);
									if (!p.uid.empty())
										flagged.push_back(p);
								}
						} catch (const net::HttpError&) {
						}
					}
					Publish([&](State& s) {
						s.flagged = flagged;
						s.friends = friends;
						s.requests = requests;
						s.me.stats = PlayerStats::Load().now;
						for (const Friend& f : friends)
							s.sent.erase(f.profile.uid);
					});
				}

				std::string Base64(const std::vector<unsigned char>& data) {
					static const char table[] =
					  "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
					std::string out;
					for (size_t i = 0; i + 2 < data.size(); i += 3) {
						const uint32_t n = data[i] << 16 | data[i + 1] << 8 | data[i + 2];
						for (int shift = 18; shift >= 0; shift -= 6)
							out += table[(n >> shift) & 63];
					}
					return out;
				}

				// -- agenda (thread do jogo) --

				std::string currentUid;
				std::string currentName;
				Presence current;
				Clock::time_point nextBeat, nextFriends, nextPeers;

				std::string Uid() { return currentUid; }
			} // namespace

			long long ServerNow() { return LocalNow() + clockOffset; }

			void Tick(const std::string& nickname, const Presence& presence) {
				// o Account lê Account.txt uma vez e guarda; consultar a cada quadro é barato
				const std::string uid = account::IsConfigured() ? account::Uid() : "";
				const auto now = Clock::now();

				if (uid != currentUid) {
					currentUid = uid;
					currentName.clear();
					current = Presence();
					nextBeat = nextFriends = nextPeers = now;
					Publish([&](State& s) {
						const unsigned revision = s.revision;
						s = State();
						s.uid = uid;
						s.revision = revision;
					});
				}
				if (uid.empty() || nickname.empty())
					return;

				if (nickname != currentName) {
					currentName = nickname;
					Post([uid, nickname] { EnsureProfile(uid, nickname); });
				}

				const bool moved = presence.server != current.server ||
				                   presence.playerId != current.playerId ||
				                   presence.playerName != current.playerName;
				if (moved) {
					const std::string left = current.server;
					if (!left.empty() && left != presence.server) {
						Post([uid, left] { LeaveServer(uid, left); });
						Publish([](State& s) { s.peers.clear(); });
					}
					current = presence;
					nextBeat = nextPeers = now;
				}

				if (now >= nextBeat) {
					nextBeat = now + std::chrono::seconds(30);
					const Presence p = current;
					Post([uid, p] { Heartbeat(uid, p); });
				}
				if (current.server.empty()) {
					if (now >= nextFriends) {
						nextFriends = now + std::chrono::seconds(20);
						Post([uid] { FetchFriends(uid); });
					}
				} else {
					if (now >= nextPeers && current.playerId >= 0) {
						nextPeers = now + std::chrono::seconds(10);
						const std::string server = current.server;
						Post([uid, server] { FetchPeers(uid, server); });
					}
					if (now >= nextFriends) {
						nextFriends = now + std::chrono::seconds(60);
						Post([uid] { FetchFriends(uid); });
					}
				}
			}

			unsigned Revision() {
				std::lock_guard<std::mutex> lock(stateMutex);
				return state.revision;
			}

			State Snapshot() {
				std::lock_guard<std::mutex> lock(stateMutex);
				return state;
			}

			void Refresh() { nextFriends = Clock::now(); }

			void SetBanned(const std::string& other, bool banned) {
				if (!Snapshot().admin || !IsUid(other) || other == Uid())
					return;
				Post([other, banned] {
					if (banned)
						Db("PUT", "banned/" + other, Json::Value(true));
					else
						Db("DELETE", "banned/" + other);
					Publish([&](State& s) { s.viewedBanned = banned; });
				});
			}

			void DismissFlag(const std::string& other) {
				if (!Snapshot().admin || !IsUid(other))
					return;
				Post([other] {
					Db("DELETE", "flags/" + other);
					Publish([&](State& s) {
						for (size_t i = 0; i < s.flagged.size(); i++)
							if (s.flagged[i].uid == other) {
								s.flagged.erase(s.flagged.begin() + i);
								break;
							}
					});
				});
			}

			void SetBio(const std::string& bio) {
				const std::string uid = Uid(), text = Clean(bio, maxBioLength * 4);
				if (uid.empty())
					return;
				Publish([&](State& s) { s.me.bio = text; });
				Post([uid, text] {
					Db("PUT", "profiles/" + uid + "/bio", Json::Value(text));
					profileCache.erase(uid);
				});
			}

			void SetAvatar(const std::string& path) {
				const std::string uid = Uid();
				if (uid.empty())
					return;

				// SDL aceita caminhos UTF-8 também no Windows
				SDL_RWops* file = SDL_RWFromFile(path.c_str(), "rb");
				if (!file)
					SPRaise("Could not open the file");
				SdlFileStream stream(file, true);
				const Handle<Bitmap> image = Bitmap::Load(stream);

				// recorta o quadrado do centro e reduz pela média dos pixels
				const int side = std::min(image->GetWidth(), image->GetHeight());
				const int left = (image->GetWidth() - side) / 2;
				const int top = (image->GetHeight() - side) / 2;
				std::vector<unsigned char> rgb;
				for (int y = 0; y < avatarSize; y++) {
					for (int x = 0; x < avatarSize; x++) {
						const int x0 = x * side / avatarSize, y0 = y * side / avatarSize;
						const int x1 = std::max(x0 + 1, (x + 1) * side / avatarSize);
						const int y1 = std::max(y0 + 1, (y + 1) * side / avatarSize);
						uint32_t sum[3] = {}, n = 0;
						for (int sy = y0; sy < y1; sy++)
							for (int sx = x0; sx < x1; sx++, n++) {
								const uint32_t c = image->GetPixel(left + sx, top + sy);
								for (int i = 0; i < 3; i++)
									sum[i] += (c >> (8 * i)) & 0xff;
							}
						for (int i = 0; i < 3; i++)
							rgb.push_back(static_cast<unsigned char>(sum[i] / n));
					}
				}
				const std::string encoded = Base64(rgb);
				Publish([&](State& s) { s.me.avatar = encoded; });
				Post([uid, encoded] {
					Db("PUT", "profiles/" + uid + "/avatar", Json::Value(encoded));
					profileCache.erase(uid);
				});
			}

			void AddFriend(const std::string& other) {
				const std::string uid = Uid();
				if (uid.empty() || !IsUid(other) || other == uid)
					return;
				Publish([&](State& s) { s.sent.insert(other); });
				Post([uid, other] {
					const Json::Value theirs = Db("GET", "requests/" + uid);
					if (theirs.isObject() && theirs.isMember(other)) {
						// ele já tinha pedido: vira amizade dos dois lados de uma vez
						Json::Value patch(Json::objectValue);
						patch["friends/" + uid + "/" + other] = true;
						patch["friends/" + other + "/" + uid] = true;
						patch["requests/" + uid + "/" + other] = Json::Value();
						Db("PATCH", "", patch);
						FetchFriends(uid);
					} else {
						Db("PUT", "requests/" + other + "/" + uid, Json::Value(true));
					}
				});
			}

			void DeclineRequest(const std::string& other) {
				const std::string uid = Uid();
				if (uid.empty() || !IsUid(other))
					return;
				Post([uid, other] {
					Db("DELETE", "requests/" + uid + "/" + other);
					FetchFriends(uid);
				});
			}

			void RemoveFriend(const std::string& other) {
				const std::string uid = Uid();
				if (uid.empty() || !IsUid(other))
					return;
				Publish([&](State& s) {
					s.friends.erase(std::remove_if(s.friends.begin(), s.friends.end(),
					                               [&](const Friend& f) {
						                               return f.profile.uid == other;
					                               }),
					                s.friends.end());
				});
				Post([uid, other] {
					Json::Value patch(Json::objectValue);
					patch["friends/" + uid + "/" + other] = Json::Value();
					patch["friends/" + other + "/" + uid] = Json::Value();
					Db("PATCH", "", patch);
					FetchFriends(uid);
				});
			}

			void Search(const std::string& query) {
				std::string q = Clean(query, 32);
				while (!q.empty() && q.back() == ' ')
					q.pop_back();
				while (!q.empty() && q.front() == ' ')
					q.erase(0, 1);
				const std::string uid = Uid();
				if (uid.empty() || q.empty())
					return;
				Publish([](State& s) {
					s.searching = s.searched = true;
					s.results.clear();
					s.error.clear();
				});
				Post([uid, q] {
					std::vector<std::string> ids;
					const bool hash = q[0] == '#';
					const std::string number = hash ? q.substr(1) : q;
					const bool isTag = (number.size() == 4 || number.size() == 5) &&
					                   std::all_of(number.begin(), number.end(), [](unsigned char c) {
						                   return std::isdigit(c);
					                   });
					if (isTag) {
						const Json::Value owner = Db("GET", "tags/" + number);
						if (owner.isString())
							ids.push_back(owner.asString());
					}
					if (!hash) {
						const Json::Value byName = Db("GET", "names/" + Escape(NameKey(q)));
						if (byName.isObject())
							for (const std::string& id : byName.getMemberNames())
								ids.push_back(id);
					}
					std::vector<Profile> results;
					for (const std::string& id : ids) {
						if (results.size() >= 30)
							break;
						const Profile p = FetchProfile(id);
						if (!p.uid.empty() && p.uid != uid)
							results.push_back(p);
					}
					Publish([&](State& s) {
						s.results = results;
						s.searching = false;
					});
				});
			}

			void View(const std::string& other) {
				if (Uid().empty() || !IsUid(other))
					return;
				Publish([](State& s) {
					s.viewed = Profile();
					s.viewedBanned = false;
				});
				Post([other] {
					const bool isBanned = Flag("banned/" + other);
					Publish([&](State& s) { s.viewedBanned = isBanned; });
					const Profile p = FetchProfile(other, true);
					bool online = false;
					long long at = 0;
					try {
						at = Num(Db("GET", "status/" + other), "at");
						online = at && ServerNow() - at <= onlineWindowMs;
					} catch (const net::HttpError&) {
						// só amigos veem o status; para os outros vale o "visto por último"
						online = ServerNow() - p.lastSeen <= onlineWindowMs;
					}
					Publish([&](State& s) {
						s.viewed = p;
						s.viewed.lastSeen = std::max(p.lastSeen, at);
						s.viewedOnline = online;
					});
				});
			}
		} // namespace social
	} // namespace client
} // namespace spades
