#include <algorithm>
#include <cctype>
#include <map>
#include <regex>
#include <set>

#include <Core/Debug.h>
#include <Core/Exception.h>
#include <Core/FileManager.h>
#include <ScriptBindings/ScriptManager.h>

#include "BSpadesSkins.h"
#include "IAudioDevice.h"
#include "IRenderer.h"
#include "TeamModels.h"

namespace spades {
	namespace client {
		namespace {
			const char* const kToolNames[] = {"Rifle", "SMG",   "Shotgun",
			                                  "Spade", "Block", "Grenade"};

			std::string Lower(std::string s) {
				for (char& c : s)
					c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
				return s;
			}

			using FileIndex = std::map<std::string, std::string>; // minúsculas -> caminho real

			void IndexDir(const std::string& root, const std::string& rel, FileIndex& out,
			              int depth) {
				std::vector<std::string> names;
				try {
					names = FileManager::EnumFiles((root + rel).c_str());
				} catch (const std::exception&) {
					return;
				}
				for (const std::string& name : names) {
					const std::string path = rel.empty() ? name : rel + "/" + name;
					if (name.find('.') == std::string::npos) { // pasta
						if (depth < 8)
							IndexDir(root, path, out, depth + 1);
						continue;
					}
					std::string key = Lower(path), real = root + path;
					// "x.weak" são marcadores vazios; o arquivo de verdade tem outra extensão
					if (key.size() > 5 && key.compare(key.size() - 5, 5, ".weak") == 0)
						continue;
					out[key] = real;
				}
			}

			const FileIndex& ProfileIndex(int profile) {
				static std::map<int, FileIndex> cache;
				auto it = cache.find(profile);
				if (it == cache.end()) {
					it = cache.emplace(profile, FileIndex()).first;
					IndexDir(BSpadesSlotDir(profile), "", it->second, 0);
				}
				return it->second;
			}

			std::string FindInProfile(int profile, const std::string& path) {
				const FileIndex& index = ProfileIndex(profile);
				const auto it = index.find(Lower(path));
				return it == index.end() ? std::string() : it->second;
			}

			std::vector<std::string> Extensions(const std::string& ext) {
				if (ext == ".opus" || ext == ".wav")
					return {ext, ext == ".opus" ? ".wav" : ".opus"};
				if (ext == ".png" || ext == ".tga")
					return {ext, ext == ".png" ? ".tga" : ".png"};
				return {ext};
			}

			// Nomes de som que significam a mesma coisa em pacotes diferentes.
			std::vector<std::string> SoundNames(const std::string& stem) {
				std::vector<std::string> names{stem};
				std::string base = stem;
				while (!base.empty() && std::isdigit(static_cast<unsigned char>(base.back())))
					base.pop_back();

				if (base == "V2Local" || base == "FireLocal")
					names.insert(names.end(), {"FireLocal", "FireLocal1", "Fire", "Fire1"});
				else if (base == "V2Third" || base == "Fire" || base == "FireMedium")
					names.insert(names.end(), {"Fire", "Fire1", "FireLocal", "FireLocal1"});
				else if (base == "ReloadLocal")
					names.push_back("Reload");
				else if (base == "Reload")
					names.push_back("ReloadLocal");
				else if (base == "CockLocal")
					names.push_back("Cock");
				else if (base == "Cock")
					names.push_back("CockLocal");
				return names;
			}

			bool HasWeaponFolder(int profile, int tool) {
				const std::string prefix = Lower(std::string("Models/Weapons/") +
				                                 kToolNames[tool] + "/");
				const auto it = ProfileIndex(profile).lower_bound(prefix);
				for (auto i = it; i != ProfileIndex(profile).end() &&
				                  i->first.compare(0, prefix.size(), prefix) == 0;
				     ++i) {
					if (i->first.find(".kv6") != std::string::npos)
						return true;
				}
				return false;
			}

			// O modelo principal da primeira pessoa de um perfil.
			std::string MainViewModel(int profile, int weapon) {
				const std::string dir =
				  std::string("Models/Weapons/") + kToolNames[weapon] + "/";
				for (const char* name : {"WeaponNoMagazine.kv6", "WeaponNoMag.kv6",
				                         "WeaponNoPump.kv6", "WeaponFP.kv6"}) {
					const std::string found = FindInProfile(profile, dir + name);
					if (!found.empty())
						return found;
				}
				return std::string();
			}

			std::string ScriptPath(int tool, bool view) {
				return std::string("Scripts/Skin/") + kToolNames[tool] +
				       (view ? "/View.as" : "/ThirdPerson.as");
			}

			// Alguns pacotes trazem o script de outra arma: se ele nem cita o modelo
			// principal do perfil, não serve.
			bool ScriptFitsModels(int profile, int tool, const std::string& script) {
				if (tool >= kBSpadesWeapons)
					return true;
				const std::string body = MainViewModel(profile, tool);
				if (body.empty())
					return true;
				const std::string name = Lower(body.substr(body.rfind('/') + 1));
				return Lower(FileManager::ReadAllBytes(script.c_str())).find(name) !=
				       std::string::npos;
			}

			std::set<std::string> ModelNames(int profile, int tool) {
				const std::string prefix =
				  Lower(std::string("Models/Weapons/") + kToolNames[tool] + "/");
				std::set<std::string> names;
				for (const auto& file : ProfileIndex(profile)) {
					if (file.first.compare(0, prefix.size(), prefix) == 0 &&
					    file.first.find(".kv6") != std::string::npos)
						names.insert(file.first);
				}
				return names;
			}

			// O script (de outro perfil) desenha uma das imagens que este perfil traz?
			bool DrawsMyImage(int profile, int tool, const std::string& script) {
				const std::string prefix = Lower(std::string("Gfx/") + kToolNames[tool] + "/");
				std::string code;
				for (const auto& file : ProfileIndex(profile)) {
					if (file.first.compare(0, prefix.size(), prefix) != 0)
						continue;
					if (code.empty())
						code = Lower(FileManager::ReadAllBytes(script.c_str()));
					if (code.find("\"gfx/" + file.first.substr(prefix.size()) + "\"") !=
					    std::string::npos)
						return true;
				}
				return false;
			}

			// Perfil cujo script serve para `profile`: o próprio ou o de um perfil com a
			// mesma arma. -1 se nenhum.
			int ScriptOwner(int profile, int tool, bool view) {
				const bool slot = tool < kBSpadesWeapons && BSpadesIsSlot(profile);
				const std::string own = FindInProfile(profile, ScriptPath(tool, view));
				if (!own.empty() && (!view || ScriptFitsModels(profile, tool, own))) {
					// script de outra arma, copiado para uma pasta sem os modelos
					if (!slot || HasWeaponFolder(profile, tool) ||
					    Lower(FileManager::ReadAllBytes(own.c_str())).find("models/weapons/") ==
					      std::string::npos)
						return profile;
				}
				if (!slot)
					return -1;

				const std::string mine = MainViewModel(profile, tool);
				if (mine.empty())
					return -1;
				auto hasScript = [&](int other) {
					return other != profile &&
					       !FindInProfile(other, ScriptPath(tool, view)).empty();
				};

				// modelos idênticos
				const std::string bytes = FileManager::ReadAllBytes(mine.c_str());
				for (int other = 0; other < 2 * kBSpadesProfiles; other++) {
					if (!hasScript(other))
						continue;
					const std::string theirs = MainViewModel(other, tool);
					if (!theirs.empty() && FileManager::ReadAllBytes(theirs.c_str()) == bytes)
						return other;
				}
				// mesmo espaço no outro time, com as mesmas peças
				const int pair = (profile + kBSpadesProfiles) % (2 * kBSpadesProfiles);
				if (hasScript(pair) && ModelNames(pair, tool) == ModelNames(profile, tool))
					return pair;
				// um script que usa a mira desenhada que este perfil traz
				// (o P4 fica de fora: a pistola pegava o script do P8 e sumia no zoom)
				for (int other = 0; view && profile % kBSpadesProfiles + 1 != 4 &&
				                    other < 2 * kBSpadesProfiles; other++) {
					if (hasScript(other) &&
					    DrawsMyImage(profile, tool,
					                 FindInProfile(other, ScriptPath(tool, view))))
						return other;
				}
				return -1;
			}

			// Espaços com os nomes antigos do OpenSpades (Sight1, Sight2...) e sem script.
			bool UsesClassicLayout(int profile, int weapon) {
				if (weapon >= kBSpadesWeapons || !BSpadesIsSlot(profile) ||
				    MainViewModel(profile, weapon).empty())
					return false;
				const std::string dir =
				  std::string("Models/Weapons/") + kToolNames[weapon] + "/";
				return FindInProfile(profile, dir + "SightRear.kv6").empty() &&
				       FindInProfile(profile, dir + "SightFront.kv6").empty();
			}

			struct ClassicMetrics {
				float gunScale = 1.0F; // modelos com o dobro da resolução
				float scale = 1.0F;    // limita armas grandes demais
				float sightHeight = -4.6F;
				bool hipAim = false; // mirar = só zoom, sem alinhar mira
				bool pin = false;    // pino desenhado dentro da mira em anel
				float bodyX = 0.0F;    // centraliza o corpo da arma na mira
				float hipZ = 0.0F;     // abaixa a arma na cintura
				float aimX = -0.09F, aimZ = 0.1F; // deslocamento no zoom sem mira
			} classicMetrics;

			float ClassicBodyX() { return classicMetrics.bodyX; }
			float ClassicHipZ() { return classicMetrics.hipZ; }
			float ClassicAimX() { return classicMetrics.aimX; }
			float ClassicAimZ() { return classicMetrics.aimZ; }

			float ClassicGunScale() { return classicMetrics.gunScale; }
			float ClassicScale() { return classicMetrics.scale; }
			float ClassicSightHeight() { return classicMetrics.sightHeight; }
			bool ClassicHipAim() { return classicMetrics.hipAim; }
			bool ClassicPin() { return classicMetrics.pin; }

			// Nome do membro declarado na linha (só declarações de campo), ou vazio.
			std::string FieldName(const std::string& line) {
				static const std::regex field(
				  "^\\s*(?:(?:private|protected)\\s+)?(?:[A-Za-z_]\\w*@?)\\s+([A-Za-z_]\\w*)"
				  "\\s*(?:\\([^;]*\\)|=[^;]*)?;.*$");
				std::smatch match;
				return std::regex_match(line, match, field) ? match[1].str() : std::string();
			}

			// Chama `visit` com cada linha e a profundidade de chaves onde ela começa.
			template <class F> void ForEachLine(const std::string& code, F visit) {
				int depth = 0;
				std::size_t start = 0;
				while (start < code.size()) {
					std::size_t end = code.find('\n', start);
					end = end == std::string::npos ? code.size() : end;
					std::string line = code.substr(start, end - start);
					if (!line.empty() && line.back() == '\r')
						line.pop_back();
					visit(line, depth);
					const std::string bare = line.substr(0, line.find("//"));
					depth += static_cast<int>(std::count(bare.begin(), bare.end(), '{'));
					depth -= static_cast<int>(std::count(bare.begin(), bare.end(), '}'));
					start = end + 1;
				}
			}

			// Scripts feitos para o OpenSpades antigo declaram campos que hoje já existem
			// em BasicViewWeapon; o AngelScript recusa a repetição, então ela é retirada.
			std::string DropInheritedFields(const std::string& code) {
				static std::set<std::string> inherited;
				if (inherited.empty()) {
					ForEachLine(FileManager::ReadAllBytes("Scripts/Skin/BasicViewWeapon.as"),
					            [&](const std::string& line, int depth) {
						            const std::string name = FieldName(line);
						            if (depth == 2 && !name.empty())
							            inherited.insert(name);
					            });
				}
				// só dentro das classes que herdam de BasicViewWeapon; as auxiliares
				// (molas, partículas) têm campos próprios com os mesmos nomes
				std::string out, header;
				ForEachLine(code, [&](const std::string& line, int depth) {
					if (depth == 1) {
						const std::string bare = line.substr(0, line.find("//"));
						if (bare.find("class ") != std::string::npos)
							header = bare;
						else
							header += " " + bare;
					}
					const std::string name = FieldName(line);
					if (depth == 2 && header.find("BasicViewWeapon") != std::string::npos &&
					    !name.empty() && inherited.count(name))
						out += "\n";
					else
						out += line + "\n";
				});
				return out;
			}

			// Um módulo por script, compilado só quando é usado.
			asIScriptModule* SkinModule(const std::string& scriptFile) {
				static std::map<std::string, asIScriptModule*> cache;
				const auto it = cache.find(scriptFile);
				if (it != cache.end())
					return it->second;

				asIScriptEngine* engine = ScriptManager::GetInstance()->GetEngine();
				const std::string name = "BSpadesSkin:" + scriptFile;
				asIScriptModule* module = nullptr;
				try {
					CScriptBuilder builder;
					ScriptManager::CheckError(builder.StartNewModule(engine, name.c_str()));
					builder.DefineWord("CLIENT");
					engine->SetDefaultNamespace("");
					for (const std::string& file :
					     {std::string("Scripts/Base/Utils.as"),
					      std::string("Scripts/Skin/BasicViewWeapon.as"),
					      std::string("Scripts/Skin/BasicViewTool.as"), scriptFile}) {
						std::string code = FileManager::ReadAllBytes(file.c_str());
						if (file == scriptFile)
							code = DropInheritedFields(code);
						ScriptManager::CheckError(builder.AddSectionFromMemory(
						  file.c_str(), code.c_str(), static_cast<unsigned int>(code.size()), 0));
					}
					if (builder.BuildModule() >= 0)
						module = engine->GetModule(name.c_str());
				} catch (const std::exception& ex) {
					SPLog("Falha ao carregar '%s': %s", scriptFile.c_str(), ex.what());
				}
				if (!module)
					SPLog("Script de perfil com erro, usando a skin padrão: %s",
					      scriptFile.c_str());
				return cache[scriptFile] = module;
			}
		} // namespace

		const char* BSpadesToolName(int tool) { return kToolNames[tool]; }

		int BSpadesBaseProfile(int teamId) {
			if (teamId != 0 && teamId != 1)
				return -1;
			return BSpadesSelectedBase(teamId);
		}

		bool BSpadesTintsBlack(int profile) {
			const int number = profile % kBSpadesProfiles + 1;
			return profile >= 0 && (number < 5 || number > 8);
		}

		std::string BSpadesResolveAsset(int profile, int tool, const std::string& path) {
			if (profile < 0 || path.compare(0, 9, "Profiles/") == 0)
				return path;

			// textura interna do motor (não existe em disco)
			if (path == "Gfx/White.tga")
				return path;

			const std::string::size_type slash = path.rfind('/');
			const std::string::size_type dot = path.rfind('.');
			if (slash == std::string::npos || dot == std::string::npos || dot < slash)
				return path;

			const std::string dir = path.substr(0, slash + 1);
			const std::string stem = path.substr(slash + 1, dot - slash - 1);
			const std::string toolName = kToolNames[tool];
			const bool sound = path.compare(0, 7, "Sounds/") == 0;
			const std::vector<std::string> names =
			  sound ? SoundNames(stem) : std::vector<std::string>{stem};

			for (const std::string& name : names) {
				for (const std::string& ext : Extensions(path.substr(dot))) {
					const std::string file = dir + name + ext;
					std::vector<std::string> places{file};
					if (file.compare(0, 4, "Gfx/") == 0) {
						places.push_back("Gfx/" + toolName + "/" + file.substr(4));
						places.push_back("Gfx/Skins/" + toolName + "/" + file.substr(4));
					}
					places.push_back("Models/Weapons/" + toolName + "/" + file);
					for (const std::string& place : places) {
						const std::string found = FindInProfile(profile, place);
						if (!found.empty())
							return found;
					}
				}
			}

			// Não completa a arma de um espaço com peças de outra arma.
			const std::string weaponDir = "Models/Weapons/" + toolName + "/";
			if (tool < kBSpadesWeapons && BSpadesIsSlot(profile) && dir == weaponDir &&
			    stem != "Weapon" && stem != "Casing" && stem != "Tracer" &&
			    HasWeaponFolder(profile, tool))
				return std::string();

			for (const std::string& name : names) {
				for (const std::string& ext : Extensions(path.substr(dot))) {
					if (TeamFileExists(dir + name + ext))
						return dir + name + ext;
				}
			}
			// uma imagem que falta (mira etc.) pode estar em outro perfil
			if (path.compare(0, 4, "Gfx/") == 0) {
				for (int other = 0; other < 2 * kBSpadesProfiles; other++) {
					const std::string found =
					  FindInProfile(other, "Gfx/" + toolName + "/" + path.substr(4));
					if (!found.empty())
						return found;
				}
			}
			return std::string();
		}

		void BSpadesPrepareClassic(IRenderer& renderer, int profile, int weapon) {
			const std::string dir = std::string("Models/Weapons/") + kToolNames[weapon] + "/";
			const std::string body = MainViewModel(profile, weapon);
			if (body.empty())
				return;

			const AABB3 bodyBox = renderer.RegisterModel(body.c_str())->GetBoundingBox();
			const AABB3 vanillaBox =
			  renderer.RegisterModel((dir + "Weapon.kv6").c_str())->GetBoundingBox();
			const float vanilla = vanillaBox.max.y - vanillaBox.min.y;
			const float length = bodyBox.max.y - bodyBox.min.y;

			classicMetrics.gunScale = 1.0F;
			const std::string held = FindInProfile(profile, dir + "Weapon.kv6");
			float reference = vanilla;
			if (!held.empty()) {
				const AABB3 box = renderer.RegisterModel(held.c_str())->GetBoundingBox();
				reference = box.max.y - box.min.y;
			}
			if (length > reference * 1.6F)
				classicMetrics.gunScale = 0.5F;
			// não deixa a arma maior que a padrão em comprimento, altura nem largura
			const float gun = classicMetrics.gunScale;
			classicMetrics.scale = std::min(
			  {1.0F, vanilla * 1.35F / (length * gun),
			   (vanillaBox.max.z - vanillaBox.min.z) * 2.0F / ((bodyBox.max.z - bodyBox.min.z) * gun),
			   (vanillaBox.max.x - vanillaBox.min.x) * 3.0F /
			     ((bodyBox.max.x - bodyBox.min.x) * gun)});

			// sem peças de mira, mira por cima do modelo
			const bool sights = !FindInProfile(profile, dir + "Sight1.kv6").empty() ||
			                    !FindInProfile(profile, dir + "Sight2.kv6").empty();
			classicMetrics.sightHeight =
			  sights ? (weapon == BSpadesSMG ? -4.9F : weapon == BSpadesRifle ? -4.6F : -4.4F)
			         : bodyBox.min.z * classicMetrics.gunScale - 0.2F;

			// shotgun baixa: desce as miras para não ficarem flutuando
			const float top = bodyBox.min.z * classicMetrics.gunScale;
			if (weapon == BSpadesShotgun && sights && top - 0.45F > classicMetrics.sightHeight)
				classicMetrics.sightHeight = top - 0.45F;

			// sem mira de ferro: P6 (grande demais) e P4 (peças soltas)
			const int number = profile % kBSpadesProfiles + 1;
			classicMetrics.hipAim = number == 6 || number == 4;
			classicMetrics.pin = number == 5 && weapon == BSpadesSMG;

			// rifles do P2 e P5: o corpo era um voxel fora do eixo das miras
			classicMetrics.bodyX = weapon == BSpadesRifle && (number == 2 || number == 5)
			                         ? -classicMetrics.gunScale
			                         : 0.0F;
			// pistola do P4 (time A): menor, e no zoom a ponta continua visível
			const bool pistol = profile == 3 && weapon == BSpadesRifle;
			if (pistol)
				classicMetrics.scale *= 0.62F;
			classicMetrics.hipZ = pistol ? 0.05F : 0.0F;
			classicMetrics.aimX = pistol ? -0.015F : -0.09F;
			classicMetrics.aimZ = pistol ? 0.11F : 0.1F;
		}

		asIScriptObject* BSpadesCreateSkin(int profile, int tool, bool view, IRenderer& renderer,
		                                   IAudioDevice& audio) {
			if (profile < 0 || (tool >= kBSpadesWeapons && tool != BSpadesSpade))
				return nullptr;

			std::string script;
			const int owner = ScriptOwner(profile, tool, view);
			if (owner >= 0)
				script = FindInProfile(owner, ScriptPath(tool, view));
			else if (view && UsesClassicLayout(profile, tool))
				script = std::string("Scripts/Skin/Classic/") + kToolNames[tool] + ".as";
			else
				return nullptr;

			asIScriptModule* module = SkinModule(script);
			if (!module)
				return nullptr;

			// Alguns pacotes copiaram o script de outra arma sem renomear a fábrica,
			// então vale qualquer "Create{View,ThirdPerson}...Skin" do arquivo.
			const std::string prefix = std::string("Create") + (view ? "View" : "ThirdPerson");
			asIScriptFunction* func = nullptr;
			module->SetDefaultNamespace("spades");
			func = module->GetFunctionByName((prefix + kToolNames[tool] + "Skin").c_str());
			for (asUINT i = 0; !func && i < module->GetFunctionCount(); i++) {
				asIScriptFunction* f = module->GetFunctionByIndex(i);
				const std::string name = f->GetName();
				if (name.compare(0, prefix.size(), prefix) == 0 && f->GetParamCount() == 2)
					func = f;
			}
			if (!func) {
				SPLog("'%s' não tem a função %s...Skin", script.c_str(), prefix.c_str());
				return nullptr;
			}

			if (owner < 0)
				BSpadesPrepareClassic(renderer, profile, tool);

			try {
				ScriptContextHandle ctx = ScriptManager::GetInstance()->GetContext();
				ScriptManager::CheckError(ctx->Prepare(func));
				ctx->SetArgObject(0, reinterpret_cast<void*>(&renderer));
				ctx->SetArgObject(1, reinterpret_cast<void*>(&audio));
				ctx.ExecuteChecked();
				auto* object = reinterpret_cast<asIScriptObject*>(ctx->GetReturnObject());
				if (object)
					object->AddRef();
				return object;
			} catch (const std::exception& ex) {
				SPLog("Erro ao criar a skin de '%s': %s", script.c_str(), ex.what());
				return nullptr;
			}
		}

		AABB3 BSpadesPartsBounds(const std::vector<BSpadesPart>& parts) {
			AABB3 bounds;
			bool first = true;
			for (const BSpadesPart& part : parts) {
				const AABB3 box =
				  (part.matrix * OBB3(part.model->GetBoundingBox())).GetBoundingAABB();
				if (first)
					bounds = box;
				else
					bounds += box;
				first = false;
			}
			return bounds;
		}

		Vector3 BSpadesVanillaCenter(IRenderer& renderer, int weapon) {
			const std::string path =
			  std::string("Models/Weapons/") + kToolNames[weapon] + "/Weapon.kv6";
			const AABB3 box = renderer.RegisterModel(path.c_str())->GetBoundingBox();
			return (box.min + box.max) * 0.5F * 0.05F;
		}

		void BSpadesNormalizeParts(IRenderer& renderer, int weapon,
		                           std::vector<BSpadesPart>& parts, int profile) {
			if (parts.empty())
				return;
			const std::string path =
			  std::string("Models/Weapons/") + kToolNames[weapon] + "/Weapon.kv6";
			const AABB3 vanilla = renderer.RegisterModel(path.c_str())->GetBoundingBox();

			// Alguns scripts deixam a arma inclinada na pose parada. A inclinação da
			// maior peça é desfeita em todas, para a arma ficar reta na mão e no chão.
			const BSpadesPart* body = nullptr;
			float bodySize = 0.0F;
			for (const BSpadesPart& part : parts) {
				const AABB3 box =
				  (part.matrix * OBB3(part.model->GetBoundingBox())).GetBoundingAABB();
				const float size = (box.max - box.min).GetLength();
				if (!body || size > bodySize) {
					body = &part;
					bodySize = size;
				}
			}
			const Vector3 x = body->matrix.GetAxis(0).Normalize();
			const Vector3 y = body->matrix.GetAxis(1).Normalize();
			const Vector3 z = body->matrix.GetAxis(2).Normalize();
			if (y.y > 0.5F && z.z > 0.5F) { // só inclinações; armas viradas ficam como estão
				const Matrix4 undo = Matrix4::FromAxis(MakeVector3(x.x, y.x, z.x),
				                                       MakeVector3(x.y, y.y, z.y),
				                                       MakeVector3(x.z, y.z, z.z),
				                                       MakeVector3(0, 0, 0));
				for (BSpadesPart& part : parts)
					part.matrix = undo * part.matrix;
			}

			const AABB3 bounds = BSpadesPartsBounds(parts);
			const float length = bounds.max.y - bounds.min.y;
			const float height = bounds.max.z - bounds.min.z;
			if (length <= 0.0F || height <= 0.0F)
				return;
			// mesmo comprimento da arma padrão, mas sem agigantar armas curtas (pistolas)
			const float maxHeight = weapon == BSpadesRifle ? 0.55F : 0.75F;
			const float scale = std::min((vanilla.max.y - vanilla.min.y) * 0.05F / length,
			                             maxHeight / height);
			// ajuste por perfil (time A): pistolas do P4 e P8 menores, anti-tanque do P9 maior
			float size = 1.0F;
			if (weapon == BSpadesRifle)
				size = profile == 3 || profile == 7 ? 0.5F : profile == 8 ? 1.7F : 1.0F;
			const Matrix4 fit = Matrix4::Scale(scale * size) *
			                    Matrix4::Translate((bounds.min + bounds.max) * -0.5F);
			for (BSpadesPart& part : parts)
				part.matrix = fit * part.matrix;
		}

		class BSpadesClassicRegistrar : public ScriptObjectRegistrar {
		public:
			BSpadesClassicRegistrar() : ScriptObjectRegistrar("BSpadesClassic") {}
			void Register(ScriptManager* manager, Phase phase) override {
				if (phase != PhaseGlobalFunction)
					return;
				asIScriptEngine* eng = manager->GetEngine();
				eng->SetDefaultNamespace("spades");
				manager->CheckError(eng->RegisterGlobalFunction(
				  "float BSpadesClassicGunScale()", asFUNCTION(ClassicGunScale), asCALL_CDECL));
				manager->CheckError(eng->RegisterGlobalFunction(
				  "float BSpadesClassicScale()", asFUNCTION(ClassicScale), asCALL_CDECL));
				manager->CheckError(eng->RegisterGlobalFunction(
				  "float BSpadesClassicSightHeight()", asFUNCTION(ClassicSightHeight),
				  asCALL_CDECL));
				manager->CheckError(eng->RegisterGlobalFunction(
				  "bool BSpadesClassicHipAim()", asFUNCTION(ClassicHipAim), asCALL_CDECL));
				manager->CheckError(eng->RegisterGlobalFunction(
				  "bool BSpadesClassicPin()", asFUNCTION(ClassicPin), asCALL_CDECL));
				manager->CheckError(eng->RegisterGlobalFunction(
				  "float BSpadesClassicBodyX()", asFUNCTION(ClassicBodyX), asCALL_CDECL));
				manager->CheckError(eng->RegisterGlobalFunction(
				  "float BSpadesClassicHipZ()", asFUNCTION(ClassicHipZ), asCALL_CDECL));
				manager->CheckError(eng->RegisterGlobalFunction(
				  "float BSpadesClassicAimX()", asFUNCTION(ClassicAimX), asCALL_CDECL));
				manager->CheckError(eng->RegisterGlobalFunction(
				  "float BSpadesClassicAimZ()", asFUNCTION(ClassicAimZ), asCALL_CDECL));
			}
		};
		static BSpadesClassicRegistrar bspadesClassicRegistrar;
	} // namespace client
} // namespace spades
