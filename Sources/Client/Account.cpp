#include "Account.h"

#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>

#include <curl/curl.h>
#include <json/json.h>

#include "AccountConfig.h"
#include "PlayerStats.h"

namespace spades {
	namespace client {
		namespace account {
			namespace {
				struct Session {
					std::string email, uid, refreshToken;
				};

				std::mutex& SessionMutex() {
					static std::mutex m;
					return m;
				}

				// lida do disco uma vez; o menu consulta a cada quadro
				std::unique_ptr<Session>& Cache() {
					static std::unique_ptr<Session> c;
					return c;
				}

				Session LoadSession() {
					std::lock_guard<std::mutex> lock(SessionMutex());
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
					std::lock_guard<std::mutex> lock(SessionMutex());
					std::unique_ptr<IStream> f(FileManager::OpenForWriting("Account.txt"));
					f->Write(s.email + "\n" + s.uid + "\n" + s.refreshToken + "\n");
					Cache().reset(new Session(s));
				}

				size_t WriteBody(char* ptr, size_t size, size_t n, void* out) {
					static_cast<std::string*>(out)->append(ptr, size * n);
					return size * n;
				}

				struct HttpError : std::runtime_error {
					long code;
					HttpError(long code, const std::string& what)
					    : std::runtime_error(what), code(code) {}
				};

				Json::Value Request(const char* method, const std::string& url,
				                    const std::string& body, const char* type) {
					std::unique_ptr<CURL, void (*)(CURL*)> curl(curl_easy_init(),
					                                            curl_easy_cleanup);
					if (!curl)
						throw std::runtime_error("curl_easy_init");
					const std::string header = std::string("Content-Type: ") + type;
					std::unique_ptr<curl_slist, void (*)(curl_slist*)> headers(
					  curl_slist_append(nullptr, header.c_str()), curl_slist_free_all);
					std::string response;
					curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
					curl_easy_setopt(curl.get(), CURLOPT_CUSTOMREQUEST, method);
					curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers.get());
					if (!body.empty())
						curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDS, body.c_str());
					curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, WriteBody);
					curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &response);
					curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
					curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 10L);
					curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, 15L);

					const CURLcode rc = curl_easy_perform(curl.get());
					if (rc != CURLE_OK)
						throw std::runtime_error(curl_easy_strerror(rc));
					long code = 0;
					curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &code);

					Json::Value root;
					Json::Reader reader;
					if (!reader.parse(response, root, false))
						throw HttpError(code, "invalid response");
					if (code >= 400) {
						std::string what = "HTTP error";
						if (root.isObject() && root["error"].isObject())
							what = root["error"]["message"].asString();
						else if (root.isObject() && root["error"].isString())
							what = root["error"].asString();
						throw HttpError(code, what);
					}
					return root;
				}

				Json::Value Auth(const std::string& action, const Json::Value& body) {
					Json::FastWriter writer;
					return Request("POST",
					               "https://identitytoolkit.googleapis.com/v1/accounts:" + action +
					                 "?key=" BSPADES_FIREBASE_API_KEY,
					               writer.write(body), "application/json");
				}

				// Soma na nuvem o que foi jogado desde a última sincronização.
				void SyncNow(Session s) {
					char* escaped = curl_easy_escape(nullptr, s.refreshToken.c_str(), 0);
					const std::string form =
					  std::string("grant_type=refresh_token&refresh_token=") + (escaped ? escaped : "");
					curl_free(escaped);
					const Json::Value token = Request(
					  "POST", "https://securetoken.googleapis.com/v1/token?key=" BSPADES_FIREBASE_API_KEY,
					  form, "application/x-www-form-urlencoded");

					s.refreshToken = token["refresh_token"].asString();
					SaveSession(s);

					const std::string url = std::string(BSPADES_FIREBASE_DB_URL) + "/users/" + s.uid +
					                        ".json?auth=" + token["id_token"].asString();
					const Json::Value cloud = Request("GET", url, "", "application/json");
					const auto get = [&cloud](const char* key) -> uint64_t {
						if (!cloud.isObject() || !cloud.isMember(key))
							return 0;
						return static_cast<uint64_t>(cloud[key].asDouble());
					};

					const StatsData local = PlayerStats::Load();
					const uint64_t kills = get("kills") + (local.kills - local.baseKills);
					const uint64_t deaths = get("deaths") + (local.deaths - local.baseDeaths);
					const uint64_t seconds = get("seconds") + (local.seconds - local.baseSeconds);

					Json::Value total(Json::objectValue);
					total["kills"] = static_cast<double>(kills);
					total["deaths"] = static_cast<double>(deaths);
					total["seconds"] = static_cast<double>(seconds);
					Json::FastWriter writer;
					Request("PUT", url, writer.write(total), "application/json");

					PlayerStats::Modify([&](StatsData& d) {
						// preserva o que foi jogado enquanto a rede respondia
						d.kills = kills + (d.kills - local.kills);
						d.deaths = deaths + (d.deaths - local.deaths);
						d.seconds = seconds + (d.seconds - local.seconds);
						d.baseKills = kills;
						d.baseDeaths = deaths;
						d.baseSeconds = seconds;
					});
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
					} catch (const HttpError& ex) {
						const std::string what = ex.what();
						if (what != "INVALID_LOGIN_CREDENTIALS" && what != "EMAIL_NOT_FOUND")
							throw;
						try {
							reply = Auth("signUp", body);
							status = Status::Registered;
						} catch (const HttpError& up) {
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
					} catch (const HttpError& ex) {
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
					SaveSession(Session());
					PlayerStats::Modify([](StatsData& d) { d = StatsData(); });
					return {Status::LoggedOut, ""};
				});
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
