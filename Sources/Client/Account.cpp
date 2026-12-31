#include "Account.h"

#include <algorithm>
#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>

#include <curl/curl.h>

#include "AccountConfig.h"
#include "Net.h"
#include "PlayerStats.h"

namespace spades {
	namespace client {
		namespace account {
			namespace {
				struct Session {
					std::string email, uid, refreshToken;
				};

				std::mutex sessionMutex;

				// lida do disco uma vez; o menu consulta a cada quadro
				std::unique_ptr<Session> sessionCache;
				std::unique_ptr<Session>& Cache() { return sessionCache; }

				Session LoadSession() {
					std::lock_guard<std::mutex> lock(sessionMutex);
					if (Cache())
						return *Cache();
					Session s;
					try {
						if (FileManager::FileExists("Account.txt")) {
							std::istringstream in(FileManager::ReadAllBytes("Account.txt"));
							std::getline(in, s.email);
							std::getline(in, s.uid);
							std::getline(in, s.refreshToken);
						}
					} catch (...) {
						return Session();
					}
					Cache().reset(new Session(s));
					return s;
				}

				// A senha nunca é gravada, só o token de sessão.
				void SaveSession(const Session& s) {
					std::lock_guard<std::mutex> lock(sessionMutex);
					std::unique_ptr<IStream> f(FileManager::OpenForWriting("Account.txt"));
					f->Write(s.email + "\n" + s.uid + "\n" + s.refreshToken + "\n");
					Cache().reset(new Session(s));
				}

				Json::Value Auth(const std::string& action, const Json::Value& body) {
					Json::FastWriter writer;
					return net::Request("POST",
					               BSPADES_FIREBASE_AUTH_URL + action +
					                 "?key=" BSPADES_FIREBASE_API_KEY,
					               writer.write(body), "application/json");
				}

				struct CachedToken {
					Token token;
					std::chrono::steady_clock::time_point at;
				};
				// Globais (e nao "static" dentro de funcao) para serem destruidos so depois
				// da thread social terminar, ao fechar o jogo.
				std::mutex tokenMutex;
				CachedToken tokenCache;

				Token Refresh(Session s) {
					std::lock_guard<std::mutex> lock(tokenMutex);
					CachedToken& cached = tokenCache;
					const auto now = std::chrono::steady_clock::now();
					if (cached.token.uid == s.uid && !cached.token.idToken.empty() &&
					    now - cached.at < std::chrono::minutes(50))
						return cached.token;
					const std::string uid = s.uid;
					s = LoadSession(); // outra thread pode ter trocado o token ou saído
					if (s.uid != uid || s.refreshToken.empty())
						throw std::runtime_error("not logged in");
					char* escaped = curl_easy_escape(nullptr, s.refreshToken.c_str(), 0);
					const std::string form =
					  std::string("grant_type=refresh_token&refresh_token=") + (escaped ? escaped : "");
					curl_free(escaped);
					const Json::Value token = net::Request(
					  "POST", BSPADES_FIREBASE_TOKEN_URL "?key=" BSPADES_FIREBASE_API_KEY, form,
					  "application/x-www-form-urlencoded");
					s.refreshToken = token["refresh_token"].asString();
					SaveSession(s);
					cached.token = {s.uid, token["id_token"].asString()};
					cached.at = now;
					return cached.token;
				}

				// Soma na nuvem o que foi jogado desde a última sincronização.
				void SyncNow(Session s) {
					const Token token = Refresh(s);
					const std::string root = BSPADES_FIREBASE_DB_URL;
					const std::string auth = ".json?auth=" + token.idToken;
					const std::string url = root + "/users/" + s.uid + auth;
					const Json::Value cloud = net::Request("GET", url, "", "application/json");

					const StatsData local = PlayerStats::Load();
					Counters total;
					if (cloud.isObject())
						for (const std::string& key : cloud.getMemberNames())
							if (cloud[key].isNumeric())
								total[key] = static_cast<uint64_t>(cloud[key].asDouble());
					for (const auto& e : local.now) {
						if (IsMaxCounter(e.first)) {
							total[e.first] = std::max(total[e.first], e.second);
						} else {
							const uint64_t base = Counter(local.base, e.first);
							total[e.first] += e.second > base ? e.second - base : 0;
						}
					}

					Json::Value body(Json::objectValue);
					for (const auto& e : total)
						body[e.first] = static_cast<double>(e.second);
					Json::FastWriter writer;
					net::Request("PUT", url, writer.write(body), "application/json");

					PlayerStats::Modify([&](StatsData& d) {
						// preserva o que foi jogado enquanto a rede respondia
						Counters merged = total;
						for (const auto& e : d.now) {
							if (IsMaxCounter(e.first))
								merged[e.first] = std::max(merged[e.first], e.second);
							else
								merged[e.first] += e.second - Counter(local.now, e.first);
						}
						d.now = merged;
						d.base = total;
					});

					// cópia pública, para o perfil que os outros veem
					try {
						net::Request("PUT", root + "/profiles/" + s.uid + "/stats" + auth,
						             writer.write(body), "application/json");
					} catch (const std::exception&) {
						// regras antigas no banco: as estatísticas privadas já foram salvas
					}
				}

				std::future<Result>& Task() {
					static std::future<Result> task;
					return task;
				}

				void Start(std::function<Result()> job) {
					if (IsBusy() || Task().valid())
						return;
					LoadSession(); // cria mutex e cache antes da tarefa: são destruídos depois dela
					PlayerStats::Load();
					Task() = std::async(std::launch::async, [job]() -> Result {
						try {
							return job();
						} catch (const std::exception& ex) {
							return {Status::Error, ex.what()};
						}
					});
				}
			} // namespace

			bool IsConfigured() {
				return std::string(BSPADES_FIREBASE_API_KEY).size() > 0 &&
				       std::string(BSPADES_FIREBASE_DB_URL).size() > 0;
			}

			std::string Email() { return LoadSession().email; }

			std::string Uid() { return LoadSession().uid; }

			bool IsBusy() {
				return Task().valid() && Task().wait_for(std::chrono::seconds(0)) !=
				                           std::future_status::ready;
			}

			void LoginOrRegister(const std::string& email, const std::string& password) {
				Start([email, password]() -> Result {
					Json::Value body(Json::objectValue);
					body["email"] = email;
					body["password"] = password;
					body["returnSecureToken"] = true;

					Status status = Status::LoggedIn;
					Json::Value reply;
					try {
						reply = Auth("signInWithPassword", body);
					} catch (const net::HttpError& ex) {
						const std::string what = ex.what();
						if (what != "INVALID_LOGIN_CREDENTIALS" && what != "EMAIL_NOT_FOUND")
							throw;
						try {
							reply = Auth("signUp", body);
							status = Status::Registered;
						} catch (const net::HttpError& up) {
							if (std::string(up.what()) == "EMAIL_EXISTS")
								return {Status::WrongPassword, email};
							throw;
						}
					}

					const Session s{email, reply["localId"].asString(),
					                reply["refreshToken"].asString()};
					SaveSession(s);
					try {
						SyncNow(s);
					} catch (const std::exception&) {
						// já está conectado; a sincronização é tentada de novo depois
					}
					return {status, email};
				});
			}

			void SendPasswordReset(const std::string& email) {
				Start([email]() -> Result {
					Json::Value body(Json::objectValue);
					body["requestType"] = "PASSWORD_RESET";
					body["email"] = email;
					Auth("sendOobCode", body);
					return {Status::ResetSent, email};
				});
			}

			void Sync() {
				Start([]() -> Result {
					const Session s = LoadSession();
					if (s.refreshToken.empty())
						return {Status::Synced, ""};
					try {
						SyncNow(s);
					} catch (const net::HttpError& ex) {
						const std::string what = ex.what();
						// sessão inválida (ex.: senha trocada): pede login de novo
						if (what == "TOKEN_EXPIRED" || what == "INVALID_REFRESH_TOKEN" ||
						    what == "USER_NOT_FOUND" || what == "USER_DISABLED")
							SaveSession(Session());
						throw;
					}
					return {Status::Synced, ""};
				});
			}

			// Só sai depois de sincronizar, para não perder nada; depois zera o local.
			void Logout() {
				Start([]() -> Result {
					SyncNow(LoadSession());
					{
						std::lock_guard<std::mutex> lock(tokenMutex);
						SaveSession(Session());
						tokenCache = CachedToken();
					}
					PlayerStats::Modify([](StatsData& d) { d = StatsData(); });
					return {Status::LoggedOut, ""};
				});
			}

			Token GetToken() {
				const Session s = LoadSession();
				if (s.refreshToken.empty())
					throw std::runtime_error("not logged in");
				return Refresh(s);
			}

			bool Poll(Result& out) {
				if (!Task().valid() || IsBusy())
					return false;
				out = Task().get();
				return true;
			}
		} // namespace account
	} // namespace client
} // namespace spades
