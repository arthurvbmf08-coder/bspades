#include <Client/BSpadesProfiles.h>

#include "ScriptManager.h"

namespace spades {
	class BSpadesScriptRegistrar : public ScriptObjectRegistrar {
	public:
		BSpadesScriptRegistrar() : ScriptObjectRegistrar("BSpades") {}
		virtual void Register(ScriptManager* manager, Phase phase) {
			if (phase != PhaseObjectMember)
				return;
			asIScriptEngine* eng = manager->GetEngine();
			eng->SetDefaultNamespace("spades");
			int r = eng->RegisterGlobalFunction(
			  "string BSpadesProfileFile(int, const string&in)",
			  asFUNCTION(client::BSpadesProfileFile), asCALL_CDECL);
			manager->CheckError(r);
			r = eng->RegisterGlobalFunction(
			  "string BSpadesDefaultFile(const string&in)",
			  asFUNCTION(client::BSpadesDefaultFile), asCALL_CDECL);
			manager->CheckError(r);
		}
	};

	static BSpadesScriptRegistrar bspadesScriptRegistrar;
} // namespace spades
