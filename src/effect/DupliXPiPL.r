#include "AEConfig.h"
#include "AE_EffectVers.h"

#ifndef AE_OS_WIN
	#include <AE_General.r>
#endif

resource 'PiPL' (16000) {
	{
		Kind { AEEffect },
		Name { "DupliX" },
		Category { "DupliX" },
#ifdef AE_OS_WIN
	#if defined(AE_PROC_INTELx64)
		CodeWin64X86 {"EffectMain"},
	#elif defined(AE_PROC_ARM64)
		CodeWinARM64 {"EffectMain"},
	#endif
#elif defined(AE_OS_MAC)
		CodeMacIntel64 {"EffectMain"},
		CodeMacARM64 {"EffectMain"},
#endif
		AE_PiPL_Version { 2, 0 },
		AE_Effect_Spec_Version { PF_PLUG_IN_VERSION, PF_PLUG_IN_SUBVERS },
		/* PF_VERSION(0,1,0,PF_Stage_DEVELOP,1) */
		AE_Effect_Version { 32769 },
		AE_Effect_Info_Flags { 0 },
		/* PIX_INDEPENDENT | I_USE_SHUTTER_ANGLE | DEEP_COLOR_AWARE | SEND_UPDATE_PARAMS_UI */
		AE_Effect_Global_OutFlags { 0x06080400 },
		/* SUPPORTS_SMART_RENDER | FLOAT_COLOR_AWARE | I_MIX_GUID_DEPENDENCIES | SUPPORTS_THREADED_RENDERING
		   | SUPPORTS_GPU_RENDER_F32 | SUPPORTS_DIRECTX_RENDERING */
		AE_Effect_Global_OutFlags_2 { 0x2A201400 },
		AE_Effect_Match_Name { "DupliX" },
		AE_Reserved_Info { 0 },
		AE_Effect_Support_URL { "https://github.com/yak9909/DupliX" }
	}
};
