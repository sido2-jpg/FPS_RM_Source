// FPSCredits.cpp

#include "FPSCredits.h"

namespace FPSCredits
{
	TArray<FString> MakeCreditLines(const TArray<FFPSCreditEntry>& Entries)
	{
		TArray<FString>Lines;
		Lines.Add(TEXT("■ 作者の名前を必ず書く素材(CC BY)"));
		for (const FFPSCreditEntry& Entry : Entries)
		{
			if (!Entry.bMustCredit) {
				continue;
			}
			Lines.Add(Entry.Title + TEXT(" / ") + Entry.Author);
			Lines.Add(TEXT("  ") + Entry.License + TEXT("  ")+ Entry.Url);
			if (!Entry.Note.IsEmpty()) {
				Lines.Add(TEXT("  ") + Entry.Note);
			}
		}
		Lines.Add(TEXT("■ そのほかの素材"));
		for (const FFPSCreditEntry& Entry : Entries) {
			if (Entry.bMustCredit) {
				continue;
			}
			Lines.Add(Entry.Title + TEXT(" / ") + Entry.Author);
			Lines.Add(TEXT("  ") + Entry.License);
		}
		return Lines;
	}

	TArray<FFPSCreditEntry> GetAllEntries()
	{
		// 1 行が素材 1 つ。順番は { 素材の名前, 作者, ライセンス, アドレス, メモ, 名前を必ず出すか }
		// (くわしい記録は Credits.md。ゲームで使っていない素材はここに書かない)
		return {
			{ TEXT("Stylized Laser Beam VFX – Free"), TEXT("QP Phantom"), TEXT("Fab"), TEXT(""), TEXT(""), false },
			{ TEXT("R7-X Sniper (White Edition)"), TEXT("Bl4ckGh0st"), TEXT("CC BY 4.0(creativecommons.org/licenses/by/4.0)"),
				TEXT("sketchfab.com/3d-models/r7-x-sniper-white-edition-0c5b2b73ac4445839983a862fbfff46a"), TEXT("大きさを調整して使用"), true },
			{ TEXT("Megascans(地面・道路・金属の素材)"), TEXT("Quixel"), TEXT("Fab"), TEXT(""), TEXT(""), false },
			{ TEXT("Vehicle Variety Pack"), TEXT("Switchboard Studios"), TEXT("Fab"), TEXT(""), TEXT(""), false },
			{ TEXT("Generic Sedan Car"), TEXT("MMCWorks"), TEXT("CC BY 4.0(creativecommons.org/licenses/by/4.0)"),
				TEXT("fab.com/listings/427e19dd-ca86-47cd-b1b2-0b0fd01d8853"), TEXT(""), true },
			{ TEXT("Paragon: Lt. Belica"), TEXT("Epic Games"), TEXT("Fab"), TEXT(""), TEXT(""), false },
			{ TEXT("FPS Weapon Bundle"), TEXT("Deadghost Interactive"), TEXT("Fab"), TEXT(""), TEXT(""), false },
			{ TEXT("Sci-Fi SMG"), TEXT("CrookedMike"), TEXT("Fab"), TEXT(""), TEXT(""), false },
			{ TEXT("Blackthorn – Dark Fantasy Greatsword"), TEXT("SpideyFR"), TEXT("Fab"), TEXT(""), TEXT(""), false },
			{ TEXT("Sci fi greatsword"), TEXT("KagurAru"), TEXT("CC BY 4.0(creativecommons.org/licenses/by/4.0)"),
				TEXT("sketchfab.com/3d-models/sci-fi-greatsword-e693993a818340b69349b9e764be7c53"), TEXT("向き・大きさ・厚みを調整して使用"), true },
			{ TEXT("Absorption FX"), TEXT("SHOGUN GAMES"), TEXT("Fab"), TEXT(""), TEXT(""), false },
			{ TEXT("Niagara Slash"), TEXT("UE Game Work"), TEXT("Fab"), TEXT(""), TEXT(""), false },
			{ TEXT("Modular Airduct Circular 01"), TEXT("Riley Queen(Poly Haven)"), TEXT("CC0"), TEXT(""), TEXT(""), false },
			{ TEXT("剣のアニメーション"), TEXT("Adobe Mixamo"), TEXT("Mixamo"), TEXT(""), TEXT(""), false },
			{ TEXT("VRM4U"), TEXT("ruyo"), TEXT("MIT License"), TEXT(""), TEXT(""), false },
			{ TEXT("AR15 Real Recording"), TEXT("SuperPhat"), TEXT("CC0 / Freesound"), TEXT(""), TEXT(""), false },
			{ TEXT("Laser Charge Up"), TEXT("magnuswaker"), TEXT("CC0 / Freesound"), TEXT(""), TEXT(""), false },
			{ TEXT("LaserRocket"), TEXT("EcoDTR"), TEXT("CC0 / Freesound"), TEXT(""), TEXT(""), false },
			{ TEXT("Huge Explosion"), TEXT("unfa"), TEXT("CC0 / Freesound"), TEXT(""), TEXT(""), false },
			{ TEXT("teleport"), TEXT("Leszek_Szary"), TEXT("CC0 / Freesound"), TEXT(""), TEXT(""), false },
			{ TEXT("land3"), TEXT("deleted_user_10023915"), TEXT("CC0 / Freesound"), TEXT(""), TEXT(""), false },
			{ TEXT("Assault Rifle Reload"), TEXT("qubodup"), TEXT("CC0 / Freesound"), TEXT(""), TEXT(""), false },
			{ TEXT("AK-47 Assault Rifle being unloaded and reloaded"), TEXT("serøutōnin--deprivəd"), TEXT("CC0 / Freesound"), TEXT(""), TEXT(""), false },
			{ TEXT("Metal Shovel Impact SFX"), TEXT("Sadiquecat"), TEXT("CC0 / Freesound"), TEXT(""), TEXT(""), false },
			{ TEXT("Different steps on wood, stone, leaves, gravel and mud"), TEXT("kdd"), TEXT("CC0 / OpenGameArt"), TEXT(""), TEXT(""), false },
		};
	}
}
