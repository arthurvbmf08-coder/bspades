#pragma once

#include <stdexcept>
#include <string>

#include <json/json.h>

namespace spades {
	namespace client {
		namespace net {
			struct HttpError : std::runtime_error {
				long code;
				HttpError(long code, const std::string& what)
				    : std::runtime_error(what), code(code) {}
			};

			/** Requisição HTTP que devolve JSON. Bloqueia: nunca chame na thread do jogo. */
			Json::Value Request(const char* method, const std::string& url, const std::string& body,
			                    const char* type);
		} // namespace net
	} // namespace client
} // namespace spades
