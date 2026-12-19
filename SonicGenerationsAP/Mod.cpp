#include <iostream>
#include "Archipelago.h"
#include "Config.h"
#include "Utils.h"
#include "APChaosEmerald.h"
#include "APBossKey.h"
#include "APRedRing.h"
#include "Globals.h"
#include <LostCodeLoader.h>

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
	return TRUE;
}

#pragma region Act Clear
/*
 * SSaveData stages go:
 * 0 - 17 (ghz1->pla2)
 * cnz1 is on 18
 * cnz2 is probably on 19
 * bms is on 20
 * bsd is on 21
 * bsl is probably on 22
 * bde is on 23
 * bpc is on 24
 * bne is probably on 25
 * blb is probably on 26
 * missions start on 27
 * bms-1 is on 117
 * blb-1 is probably on 123
 * no idea whats taking the remaining of the 142 slots
 */

void __fastcall OnStageClear(uint32_t index)
{
	if (index >= 0 && index <= 17) // ghz1->pla2
		Archipelago::TryCheckLocation(Archipelago::ELocation::eLocationClearGHZ1 + index);
	else if (index >= 20 && index <= 25) // bms -> bne
		Archipelago::TryCheckLocation(Archipelago::ELocation::eLocationClearBMS + (index - 20));
	else if (index == 26) // blb
	{
		if (Archipelago::TryCheckLocation(Archipelago::ELocation::eLocationClearBLB) && !Archipelago::GameSettings.HardBosses)
			AP_StoryComplete();
	}
	else if (index >= 27 && index <= 116) // ghz11->pla25
		Archipelago::TryCheckLocation(Archipelago::ELocation::eLocationClearGHZ11 + (index - 27));
	else if (index >= 117 && index <= 122) // bms1->bne1
		Archipelago::TryCheckLocation(Archipelago::ELocation::eLocationClearBMS1 + (index - 117));
	else if (index == 123) // blb1
	{
		if (Archipelago::TryCheckLocation(Archipelago::ELocation::eLocationClearBLB1) && Archipelago::GameSettings.HardBosses)
			AP_StoryComplete();
	}
}

uint32_t StageClear_ASMReturnAddress_OK = 0xD585F1;
uint32_t StageClear_ASMReturnAddress_NG = 0xD58661;
void __declspec(naked) StageClear_ASM()
{
	__asm
	{
		push ecx
		push eax
		mov ecx, eax
		call[OnStageClear]
		pop eax
		pop ecx

		cmp eax, 142
		jae NG

		jmp[StageClear_ASMReturnAddress_OK]

		NG:
		jmp[StageClear_ASMReturnAddress_NG]
	}
}
#pragma endregion

#pragma region Main Menu
// 0x10840 -- HE1ML CSaveLoadTestPC::SaveContentsRead hook.
// it completely replaces the original func and im pretty sure it does it *after* loading all the mods, so we gotta hook that instead of re-hooking the original
uint32_t HEMLSaveContentsReadHook_Offset = 0x10840;
HOOK(bool, __fastcall, HEMLSaveContentsReadHook, Utils::Offset<uint32_t>(L"dinput8.dll", HEMLSaveContentsReadHook_Offset), void* ecx, void* edx, void* buffer, size_t bufsize)
{
	bool value = originalHEMLSaveContentsReadHook(ecx, edx, buffer, bufsize);

	if (!Archipelago::HasTriedInit)
		Archipelago::InitAP();

	return value;
}

// prevents selecting menu options until authenticated.
// todo: make this only apply to new game / continue
uint32_t MenuConfirmPressed_ASMReturnAddress = 0x572c23;
void __declspec(naked) MenuConfirmPressed_ASM()
{
	__asm
	{
		push eax
		push ecx
		call[AP_GetConnectionStatus]
		cmp eax, 2
		pop ecx
		pop eax
		jz OK

		pop edi
		pop esi
		pop ebp
		pop ebx
		mov esp,ebp
		pop ebp
		ret

		OK:
		cmp dword ptr[ebx + 0x1EA], 0
		jmp[MenuConfirmPressed_ASMReturnAddress]
	}
}
#pragma endregion

#pragma region White Space
HOOK(void, __fastcall, LastBossEntranceCollisionEntered, 0x4DF110, void* pThis)
{
	printf("trying to show last boss guide, need: %d, have: %d\n", Archipelago::GameSettings.CollectionRequiredCount, Archipelago::NumCollectionItems);

	if (Archipelago::NumCollectionItems < Archipelago::GameSettings.CollectionRequiredCount) // always true if disabled and required count is 0
		return;

	originalLastBossEntranceCollisionEntered(pThis);
}

bool IsInMenu()
{
	return Sonic::CApplicationDocument::GetInstance()->m_pMember->m_spGameParameter->m_pStageParameter->TerrainArchiveName == "";
}

bool HasDreamcastEra()
{
	return Archipelago::IsLocationChecked(Archipelago::ELocation::eLocationClearBDE);
}

bool HasModernEra()
{
	return Archipelago::IsLocationChecked(Archipelago::ELocation::eLocationClearBPC);
}

uint32_t D58770Hook_ASMReturnAddress_NG = 0xD5877A;
// checks stage info in the save file and returns completion flags & 1
// return 1 outright if its a rival or an unlocked stage
// the lb/rb shortcuts use this for regular stages, so those must be accounted for too
void __declspec(naked) D58770Hook_ASM()
{
	__asm
	{
		push eax

		cmp eax,23 ; bde
		jge NG
		
		cmp eax,20 ; bms
		jge OK

		cmp eax,5 ; ghz1-ssz2
		jle OK

		cmp eax,12 ; csc1-pla2
		jge CheckBPCClear

		; sph1-ssh2
		call[HasDreamcastEra]
		test eax,eax
		jz NG

		OK:
		pop eax
		mov eax,1
		ret 4

		NG:
		pop eax
		cmp eax,142
		jmp[D58770Hook_ASMReturnAddress_NG]

		CheckBPCClear:
		call[HasModernEra]
		test eax,eax
		jz NG
		jmp OK
	}
}

uint32_t WaitStageClearHook_ASMReturnAddress_OK = 0xD73ADF;
uint32_t WaitStageClearHook_ASMReturnAddress_NG = 0xD73B55;
void __declspec(naked) WaitStageClearHook_ASM()
{
	__asm
	{
		cmp edi,23 ; bde
		jz PotentialNG

		OK:
		mov eax,dword ptr ss:[esp + 0x10]
		jmp[WaitStageClearHook_ASMReturnAddress_OK]

		PotentialNG:
		and al,1
		jz NG
		jmp OK

		NG:
		jmp[WaitStageClearHook_ASMReturnAddress_NG]
	}
}

uint32_t IsStageClearedHook_ASMReturnAddress_OK = 0xD73821;
uint32_t IsStageClearedHook_ASMReturnAddress_NG = 0xD73868;
void __declspec(naked) IsStageClearedHook_ASM()
{
	// edi is stage index
	// cpz2 needs its own edge case:
	// if its always OK, it causes the cutscene to play after your second level
	// if we use original behaviour, it can freak out the games progression tracking
	// so we need to check if we are in the menu (ie not in any stage) and decide what to do from there
	__asm
	{
		test edi,edi ; ghz1
		jz PotentialNG

		cmp edi,3 ; cpz2
		jz CPZ2

		OK:
		mov eax,1
		jmp[IsStageClearedHook_ASMReturnAddress_OK]

		PotentialNG:
		and al,1
		jz NG ; this is stupid
		jmp OK

		NG:
		jmp[IsStageClearedHook_ASMReturnAddress_NG]

		CPZ2:
		push ecx
		call[IsInMenu]
		pop ecx
		test al,al
		jnz OK
		jmp PotentialNG
	}
}
#pragma endregion

void InitHooks()
{
	APChaosEmerald::InstallHooks();
	APBossKey::InstallHooks();
	APRedRing::InstallHooks();

	INSTALL_HOOK(HEMLSaveContentsReadHook);
	INSTALL_HOOK(LastBossEntranceCollisionEntered);

	WRITE_JUMP(0xD585EA, StageClear_ASM);
	WRITE_JUMP(0x572C1C, MenuConfirmPressed_ASM);

	// Allow playing stages in any order
	WRITE_JUMP(0xD58775, D58770Hook_ASM); // rival entry

	// The following are set up in a huge func which seems to be the constructor for Sonic::Sequence::CStoryImpl
	// These are not called directly so they were not fun to find
	// Method for finding what to patch:
	// - a normal savefile with everything up to ssz2 unlocked
	// - a savefile with only ghz1/2 completed
	// - compare which jumps are taken between the two, with the first having ssz2 set to completed
	// Then, a full run through of the game to see if anything important broke (for example, the entire intro of the game)
	// If something broke, usually it just means more than a simple patch is needed and it needs to jump out to one of those ASM funcs
	// This whole thing suuuuucks
	
	// WaitStageClear
	WRITE_JUMP(0xD73AD9, WaitStageClearHook_ASM);
	WRITE_NOP(0xD73B17, 2);
	WRITE_MEMORY(0xD73B27, uint8_t, 0xEB);

	// IsStageCleared
	WRITE_JUMP(0xD7381A, IsStageClearedHook_ASM);
}

extern "C" __declspec(dllexport) void OnFrame()
{
	// todo: queue prompts and display them via imgui (horror)
	if (AP_IsInit())
	{
		if (AP_IsMessagePending())
		{
			//AP_Message* msg = AP_GetLatestMessage();
			AP_ClearLatestMessage();
		}
	}

	Hedgehog::Base::TSynchronizedPtr<Sonic::CApplicationDocument> pDoc = Sonic::CApplicationDocument::GetInstance();

	if (!pDoc)
		return;

	// a bit hacky but i dont want to have to type this whole path out every time i need to access it
	if (pDoc->m_pMember->m_spGameParameter->m_pSaveData == Globals::pSaveData)
		return;

	Globals::pSaveData = pDoc->m_pMember->m_spGameParameter->m_pSaveData;
	printf("New save data address: %p (CGameParameter: %p)\n", pDoc->m_pMember->m_spGameParameter->m_pSaveData, pDoc->m_pMember->m_spGameParameter.get());
}

extern "C" __declspec(dllexport) void Init(ModInfo* info)
{
	std::string path = info->CurrentMod->Path;
	size_t pos = path.find_last_of("\\/");
	if (pos != std::string::npos)
		path.erase(pos + 1);
	path += "Config.ini";
	Config::ConfigPath = path;

	InitHooks();
}