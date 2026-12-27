#pragma once

#include <string>
#include <unordered_map>

#include <Core/FileManager.h>

namespace spades {
	namespace client {
		// consulta o disco uma vez só; isto é chamado várias vezes por quadro
		inline bool TeamFileExists(const std::string& path) {
			static std::unordered_map<std::string, bool> cache;
			const auto it = cache.find(path);
			if (it != cache.end())
				return it->second;
			return cache[path] = FileManager::FileExists(path.c_str());
		}

		// Cada time usa Models/Player/TeamA ou TeamB/<arma>/ quando o arquivo existe.
		inline std::string TeamModelFile(const std::string& modelPath, const std::string& file,
		                                 int teamId) {
			const std::string prefix = "Models/Player/";
			if ((teamId != 0 && teamId != 1) || modelPath.compare(0, prefix.size(), prefix) != 0)
				return modelPath + file;

			const std::string teamPath = prefix + (teamId == 0 ? "TeamA/" : "TeamB/")
				                             + modelPath.substr(prefix.size());
			if (TeamFileExists(teamPath + file))
				return teamPath + file;

			// sem versão "Right" para o time: usa a do outro lado
			const std::string::size_type right = file.find("Right");
			if (right != std::string::npos) {
				std::string other = file;
				other.erase(right, 5);
				if (TeamFileExists(teamPath + other))
					return teamPath + other;
			}

			return modelPath + file;
		}
	} // namespace client
} // namespace spades
