#include "Taunts.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <mutex>
#include <thread>

#include <curl/curl.h>
#include <json/json.h>

#include "Account.h"
#include "AccountConfig.h"
#include "Emotes.h"
#include "Net.h"
#include "PlayerStats.h" // EncodeKey
#include <Core/Debug.h>

namespace spades {
	namespace client {
		namespace taunts {
			namespace {
				std::string Path(const std::string& server) {
					const std::string key = EncodeKey(server);
					char* e = curl_easy_escape(nullptr, key.c_str(), static_cast<int>(key.size()));
					const std::string out = std::string("taunts/") + (e ? e : "");
					curl_free(e);
					return out;
				}
			} // namespace

			struct Channel::Stream {
				std::string path, uid;
				std::atomic<bool> stop{false};
				std::mutex mutex;
				std::vector<Event> events;

				// só a thread de leitura
				std::string buffer, event;
				bool first = true; // o 1º "put" é o que já estava no banco: ignorado
				bool reconnect = false;
				std::thread thread;

				Stream(const std::string& path, const std::string& uid) : path(path), uid(uid) {
					thread = std::thread([this] { Run(); });
				}
				~Stream() {
					stop = true;
					thread.join();
				}

				void Line(const std::string& line) {
					if (line.compare(0, 7, "event: ") == 0) {
						event = line.substr(7);
						if (event == "auth_revoked" || event == "cancel")
							reconnect = true;
						return;
					}
					if (line.compare(0, 6, "data: ") != 0 || event != "put")
						return;
					Json::Value v;
					Json::Reader reader;
					if (!reader.parse(line.substr(6), v, false) || !v.isObject())
						return;
					if (first) {
						first = false;
						return;
					}
					const Json::Value& data = v["data"];
					if (!v["path"].isString() || v["path"].asString() == "/" + uid ||
					    !data.isObject() || !data["id"].isInt() || !data["taunt"].isInt() ||
					    !data["name"].isString())
						return;
					const Event e{data["id"].asInt(), data["taunt"].asInt(),
					              data["name"].asString()};
					if (!(e.taunt >= 1 && e.taunt <= count) &&
					    !(e.taunt >= emoteCode && e.taunt <= emoteCode + emotes::count))
						return;
					std::lock_guard<std::mutex> lock(mutex);
					if (events.size() < 32)
						events.push_back(e);
				}

				static size_t Write(char* ptr, size_t size, size_t n, void* self) {
					Stream& s = *static_cast<Stream*>(self);
					s.buffer.append(ptr, size * n);
					size_t end;
					while ((end = s.buffer.find('\n')) != std::string::npos) {
						s.Line(s.buffer.substr(0, end));
						s.buffer.erase(0, end + 1);
					}
					if (s.reconnect || s.buffer.size() > 1024 * 1024)
						return 0;
					return size * n;
				}

				static int Progress(void* self, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
					return static_cast<Stream*>(self)->stop ? 1 : 0;
				}

				void Listen() {
					const std::string url = std::string(BSPADES_FIREBASE_DB_URL) + "/" + path +
					                        ".json?auth=" + account::GetToken().idToken;
					std::unique_ptr<CURL, void (*)(CURL*)> curl(curl_easy_init(),
					                                            curl_easy_cleanup);
					if (!curl)
						return;
					std::unique_ptr<curl_slist, void (*)(curl_slist*)> headers(
					  curl_slist_append(nullptr, "Accept: text/event-stream"),
					  curl_slist_free_all);
					buffer.clear();
					event.clear();
					first = true;
					reconnect = false;
					curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
					curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers.get());
					curl_easy_setopt(curl.get(), CURLOPT_FOLLOWLOCATION, 1L);
					curl_easy_setopt(curl.get(), CURLOPT_FAILONERROR, 1L);
					curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, Write);
					curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, this);
					curl_easy_setopt(curl.get(), CURLOPT_XFERINFOFUNCTION, Progress);
					curl_easy_setopt(curl.get(), CURLOPT_XFERINFODATA, this);
					curl_easy_setopt(curl.get(), CURLOPT_NOPROGRESS, 0L);
					curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
					curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 10L);
					// o Firebase manda "keep-alive" a cada 30 s; 75 s mudo = conexão morta
					curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_LIMIT, 1L);
					curl_easy_setopt(curl.get(), CURLOPT_LOW_SPEED_TIME, 75L);
					const CURLcode rc = curl_easy_perform(curl.get());
					if (rc != CURLE_OK && !stop && !reconnect)
						SPLog("Taunts: %s", curl_easy_strerror(rc));
				}

				void Run() {
					while (!stop) {
						try {
							Listen();
						} catch (const std::exception& ex) {
							SPLog("Taunts: %s", ex.what());
						}
						// espera antes de reconectar
						for (int i = 0; i < 50 && !stop; i++)
							std::this_thread::sleep_for(std::chrono::milliseconds(100));
					}
				}
			};

			Channel::Channel() {}
			Channel::~Channel() {}

			void Channel::SetServer(const std::string& newServer) {
				const std::string uid = account::IsConfigured() ? account::Uid() : "";
				const std::string wanted = uid.empty() ? "" : newServer;
				if (wanted == server)
					return;
				server = wanted;
				stream.reset();
				if (!server.empty())
					stream.reset(new Stream(Path(server), uid));
			}

			void Channel::Send(int playerId, const std::string& name, int taunt) {
				if (!stream)
					return;
				Json::Value at(Json::objectValue);
				at[".sv"] = "timestamp"; // muda sempre: o mesmo taunt gera um novo evento
				Json::Value body(Json::objectValue);
				body["at"] = at;
				body["id"] = playerId;
				body["taunt"] = taunt;
				body["name"] = name.substr(0, 64);
				const std::string path = stream->path + "/" + stream->uid;
				Json::FastWriter writer;
				const std::string text = writer.write(body);
				std::thread([path, text] {
					try {
						net::Request("PUT",
						             std::string(BSPADES_FIREBASE_DB_URL) + "/" + path +
						               ".json?auth=" + account::GetToken().idToken,
						             text, "application/json");
					} catch (const std::exception& ex) {
						SPLog("Taunts: %s", ex.what());
					}
				}).detach();
			}

			std::vector<Event> Channel::Poll() {
				std::vector<Event> out;
				if (stream) {
					std::lock_guard<std::mutex> lock(stream->mutex);
					out.swap(stream->events);
				}
				return out;
			}
		} // namespace taunts
	} // namespace client
} // namespace spades
