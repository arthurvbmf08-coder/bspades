#include <algorithm>
#include <sstream>

#include <Core/FileManager.h>
#include <Core/Settings.h>

#include "BSpadesProfiles.h"
#include "TeamModels.h"

// 0 = tema (um perfil para tudo), 1 = personalizado.
DEFINE_SPADES_SETTING(cg_bsCustom, "0");
DEFINE_SPADES_SETTING(cg_bsTheme, "1");

// Personalizado: base de cada time (A = time 0, B = time 1) e escolhas por
// arma; nas escolhas, 0 = usa a base do time.
DEFINE_SPADES_SETTING(cg_bsBaseA, "1");
DEFINE_SPADES_SETTING(cg_bsBaseB, "1");
DEFINE_SPADES_SETTING(cg_bsPickCharARifle, "0");
DEFINE_SPADES_SETTING(cg_bsPickCharASMG, "0");
DEFINE_SPADES_SETTING(cg_bsPickCharAShotgun, "0");
DEFINE_SPADES_SETTING(cg_bsPickGunARifle, "0");
DEFINE_SPADES_SETTING(cg_bsPickGunASMG, "0");
DEFINE_SPADES_SETTING(cg_bsPickGunAShotgun, "0");
DEFINE_SPADES_SETTING(cg_bsPickCharBRifle, "0");
DEFINE_SPADES_SETTING(cg_bsPickCharBSMG, "0");
DEFINE_SPADES_SETTING(cg_bsPickCharBShotgun, "0");
DEFINE_SPADES_SETTING(cg_bsPickGunBRifle, "0");
DEFINE_SPADES_SETTING(cg_bsPickGunBSMG, "0");
DEFINE_SPADES_SETTING(cg_bsPickGunBShotgun, "0");

namespace spades {
	namespace client {
		namespace {
			const char* const kWeaponNames[] = {"Rifle", "SMG", "Shotgun"};

			bool SlotHasWeapon(int profile, int weapon) {
				const std::string dir =
				  BSpadesSlotDir(profile) + "Models/Weapons/" + kWeaponNames[weapon] + "/";
				for (const char* file : {"Weapon.kv6", "WeaponNoMagazine.kv6", "WeaponNoMag.kv6",
				                         "WeaponNoPump.kv6", "WeaponFP.kv6"}) {
					if (TeamFileExists(dir + file))
						return true;
				}
				// arma desenhada só com imagens (a shotgun do P9): script sem modelos
				const std::string script =
				  BSpadesSlotDir(profile) + "Scripts/Skin/" + kWeaponNames[weapon] + "/View.as";
				return TeamFileExists(script) &&
				       FileManager::ReadAllBytes(script.c_str()).find("Models/Weapons/") ==
				         std::string::npos;
			}

			bool SlotIsEmpty(int profile) {
				for (int w = 0; w < kBSpadesWeapons; w++) {
					if (SlotHasWeapon(profile, w))
						return false;
					const std::string dir =
					  BSpadesSlotDir(profile) + "Models/Player/" + kWeaponNames[w] + "/";
					for (const char* file : {"Head.kv6", "Torso.kv6", "Arms.kv6", "Arm.kv6",
					                         "Leg.kv6", "Dead.kv6"}) {
						if (TeamFileExists(dir + file))
							return false;
					}
				}
				return true;
			}

			// nome opcional em name.txt (primeira linha, até 24 letras)
			std::string SlotName(int profile) {
				const std::string path = BSpadesSlotDir(profile) + "name.txt";
				if (!TeamFileExists(path))
					return std::string();
				const std::string name = FileManager::ReadAllBytes(path.c_str());
				return name.substr(0, std::min<std::size_t>(name.find_first_of("\r\n"), 24));
			}
		} // namespace

		std::string BSpadesSlotDir(int profile) {
			return std::string("Profiles/Team") + (profile < kBSpadesProfiles ? "A" : "B") +
			       "/P" + std::to_string(profile % kBSpadesProfiles + 1) + "/";
		}

		bool BSpadesIsSlot(int profile) {
			return profile >= 0 && profile < 2 * kBSpadesProfiles &&
			       profile % kBSpadesProfiles != 0;
		}

		int BSpadesSelectedBase(int teamId) {
			const int base = teamId == 0 ? (int)cg_bsBaseA : (int)cg_bsBaseB;
			return BSpadesProfileId(teamId, BSpadesResolveProfile((int)cg_bsCustom != 0,
			                                                      (int)cg_bsTheme, base, 0));
		}

		int BSpadesCharacterProfile(int weapon, int teamId) {
			if ((teamId != 0 && teamId != 1) || weapon < 0 || weapon >= kBSpadesWeapons)
				return -1;

			const int specific[2][kBSpadesWeapons] = {
			  {(int)cg_bsPickCharARifle, (int)cg_bsPickCharASMG, (int)cg_bsPickCharAShotgun},
			  {(int)cg_bsPickCharBRifle, (int)cg_bsPickCharBSMG, (int)cg_bsPickCharBShotgun}};
			const int base = teamId == 0 ? (int)cg_bsBaseA : (int)cg_bsBaseB;

			return BSpadesProfileId(
			  teamId, BSpadesResolveProfile((int)cg_bsCustom != 0, (int)cg_bsTheme, base,
			                                specific[teamId][weapon]));
		}

		int BSpadesWeaponProfile(int weapon, int teamId) {
			if ((teamId != 0 && teamId != 1) || weapon < 0 || weapon >= kBSpadesWeapons)
				return -1;

			const int specific[2][kBSpadesWeapons] = {
			  {(int)cg_bsPickGunARifle, (int)cg_bsPickGunASMG, (int)cg_bsPickGunAShotgun},
			  {(int)cg_bsPickGunBRifle, (int)cg_bsPickGunBSMG, (int)cg_bsPickGunBShotgun}};
			const int base = teamId == 0 ? (int)cg_bsBaseA : (int)cg_bsBaseB;

			const int profile = BSpadesProfileId(
			  teamId, BSpadesResolveProfile((int)cg_bsCustom != 0, (int)cg_bsTheme, base,
			                                specific[teamId][weapon]));
			return (BSpadesIsSlot(profile) && !SlotHasWeapon(profile, weapon))
			         ? BSpadesProfileId(teamId, 1)
			         : profile;
		}

		std::string BSpadesWeaponModel(int weapon, int profile) {
			const std::string dir = std::string("Models/Weapons/") + kWeaponNames[weapon] + "/";

			if (BSpadesIsSlot(profile)) {
				for (const char* file :
				     {"Weapon.kv6", "WeaponNoMagazine.kv6", "WeaponNoPump.kv6"}) {
					const std::string path = BSpadesSlotDir(profile) + dir + file;
					if (TeamFileExists(path))
						return path;
				}
				// sem modelo próprio: em terceira pessoa continua a arma P1 do time
				return BSpadesWeaponModel(
				  weapon, BSpadesProfileId(profile < kBSpadesProfiles ? 0 : 1, 1));
			} else if (profile >= 0) { // P1: o padrão do time
				const std::string path = dir + (profile < kBSpadesProfiles ? "TeamA/" : "TeamB/") + "Weapon.kv6";
				const std::string file = BSpadesDefaultFile(path);
				if (TeamFileExists(file))
					return file;
			}

			return dir + "Weapon.kv6";
		}

		std::string BSpadesDefaultFile(const std::string& file) {
			for (int team = 0; team < 2; team++) {
				const std::string folder = team == 0 ? "/TeamA/" : "/TeamB/";
				const std::string::size_type at = file.find(folder);
				if (at == std::string::npos)
					continue;
				std::string path = file;
				path.erase(at + 1, folder.size() - 1);
				path = BSpadesSlotDir(BSpadesProfileId(team, 1)) + path;
				if (TeamFileExists(path))
					return path;
			}
			return file;
		}

		std::string BSpadesProfileFile(int profile, const std::string& file) {
			if (BSpadesIsSlot(profile)) {
				const std::string path = BSpadesSlotDir(profile) + file;
				if (TeamFileExists(path))
					return path;
			}
			return file;
		}

		bool BSpadesModelTuning(const std::string& path, Matrix4& out) {
			// "Profiles/Team<A|B>/P<n>/<modelo>"
			if (path.compare(0, 14, "Profiles/TeamA") != 0 &&
			    path.compare(0, 14, "Profiles/TeamB") != 0)
				return false;
			const std::string::size_type slash = path.find('/', 15);
			if (slash == std::string::npos)
				return false;
			const std::string file = path.substr(0, slash + 1) + "adjust.txt";
			if (!TeamFileExists(file))
				return false;

			std::istringstream lines(FileManager::ReadAllBytes(file.c_str()));
			std::string line;
			while (std::getline(lines, line)) {
				std::istringstream words(line);
				std::string model;
				float scale, x, y, z;
				if (words >> model >> scale >> x >> y >> z && model == path.substr(slash + 1)) {
					out = Matrix4::Translate(x, y, z) * Matrix4::Scale(scale);
					return true;
				}
			}
			return false;
		}

		std::string BSpadesProfileLabel(int teamId, int number) {
			number = std::min(std::max(number, 1), kBSpadesProfiles);
			const std::string label = "P" + std::to_string(number) +
			                          (teamId == 0 ? " [TEAM A]" : " [TEAM B]");
			if (number == 1)
				return label + " (default)";

			const int profile = BSpadesProfileId(teamId, number);
			if (SlotIsEmpty(profile))
				return label + " (empty)";

			const std::string name = SlotName(profile);
			return name.empty() ? label : label + ": " + name;
		}

		std::string BSpadesThemeLabel(int number) {
			number = std::min(std::max(number, 1), kBSpadesProfiles);
			const std::string label = "P" + std::to_string(number);
			if (number == 1)
				return label + " (default)";

			const int a = BSpadesProfileId(0, number);
			const int b = BSpadesProfileId(1, number);
			const bool emptyA = SlotIsEmpty(a), emptyB = SlotIsEmpty(b);
			if (emptyA && emptyB)
				return label + " (empty)";
			if (emptyA || emptyB)
				return label + (emptyB ? " (TEAM A only)" : " (TEAM B only)");

			const std::string nameA = SlotName(a), nameB = SlotName(b);
			if (nameA.empty() && nameB.empty())
				return label;
			if (nameA == nameB || nameB.empty())
				return label + ": " + nameA;
			if (nameA.empty())
				return label + ": " + nameB;
			return label + ": " + nameA + " / " + nameB;
		}
	} // namespace client
} // namespace spades
