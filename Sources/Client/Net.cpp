#include "Net.h"

#include <memory>

#include <curl/curl.h>

namespace spades {
	namespace client {
		namespace net {
			namespace {
				size_t WriteBody(char* ptr, size_t size, size_t n, void* out) {
					std::string& s = *static_cast<std::string*>(out);
					if (s.size() + size * n > 4 * 1024 * 1024)
						return 0; // resposta grande demais
					s.append(ptr, size * n);
					return size * n;
				}
			} // namespace

			Json::Value Request(const char* method, const std::string& url, const std::string& body,
			                    const char* type) {
				std::unique_ptr<CURL, void (*)(CURL*)> curl(curl_easy_init(), curl_easy_cleanup);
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
		} // namespace net
	} // namespace client
} // namespace spades
