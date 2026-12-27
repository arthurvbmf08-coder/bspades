#!/usr/bin/env python3
"""Aplica no código do ZeroSpades os corpos por time. Uso: python apply.py PASTA_DO_CODIGO"""
import re, sys, pathlib

root = pathlib.Path(sys.argv[1]) / "Sources" / "Client"

HEADER = '''#pragma once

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

		// Time B (índice 1) usa Models/Player/TeamB/<arma>/ quando o arquivo existe.
		inline std::string TeamModelFile(const std::string& modelPath, const std::string& file,
		                                 int teamId) {
			const std::string prefix = "Models/Player/";
			if (teamId != 1 || modelPath.compare(0, prefix.size(), prefix) != 0)
				return modelPath + file;

			const std::string teamPath = prefix + "TeamB/" + modelPath.substr(prefix.size());
			if (TeamFileExists(teamPath + file))
				return teamPath + file;

			// sem versão "Right" para o time B: usa a do outro lado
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
'''

# casa com (modelPath + "Qualquer.kv6").c_str(), inclusive em código novo (gore)
CALL = re.compile(r'\(\s*modelPath\s*\+\s*("[^"\n]+\.kv6")\s*\)\.c_str\(\)')

changes = {}

def patch(name, team):
    path = root / name
    text = path.read_bytes().decode("utf-8")
    eol = "\r\n" if "\r\n" in text else "\n"
    text = text.replace("\r\n", "\n")
    if "TeamModels.h" in text:
        sys.exit(f"{name}: já foi alterado")
    text, n = CALL.subn(lambda m: f"TeamModelFile(modelPath, {m.group(1)}, {team}).c_str()", text)
    if n == 0:
        sys.exit(f"{name}: não achei os carregamentos de modelo")
    text, k = re.subn(r'(#include "%s\.h"\n)' % path.stem, r'\1#include "TeamModels.h"\n', text, count=1)
    if k != 1:
        sys.exit(f"{name}: não achei o include principal")
    changes[path] = (text, eol, n)

def edit(name, old_regex, new, what):
    path = root / name
    if path in changes:
        text, eol, n = changes[path]
    else:
        raw = path.read_bytes().decode("utf-8")
        eol = "\r\n" if "\r\n" in raw else "\n"
        text, n = raw.replace("\r\n", "\n"), 0
    text, k = re.subn(old_regex, new, text, count=1)
    if k != 1:
        sys.exit(f"{name}: não achei {what}")
    changes[path] = (text, eol, n)

patch("ClientPlayer.cpp", "p.GetTeamId()")
patch("Corpse.cpp", "teamId")
# o cadáver precisa lembrar o time do jogador
edit("Corpse.h", r'(\n([ \t]*)bool isZombiePlayer;)', r'\1\n\2int teamId;', "o campo isZombiePlayer")
edit("Corpse.cpp", r'(\n([ \t]*)isZombiePlayer = ([^;\n]+);)',
     lambda m: f"{m.group(1)}\n{m.group(2)}teamId = {m.group(3).split('.')[0].split('->')[0]}.GetTeamId();",
     "onde isZombiePlayer é definido")

# só grava depois que todas as alterações deram certo
for path, (text, eol, n) in changes.items():
    path.write_bytes(text.replace("\n", eol).encode("utf-8"))
    print(path.name, "alterado" + (f" ({n} modelos)" if n else ""))
(root / "TeamModels.h").write_text(HEADER, encoding="utf-8")
print("TeamModels.h criado")
