//------------------------------------------------------------------------------------------------
//! Real-world F-35B Lightning II store catalog (mass, external drag, and X-band RCS penalty).
//!
//! All values reflect public engineering approximations:
//!  - Internal bay carriage (`inBay == true`): 0.0 drag, 0.0 m^2 external RCS penalty.
//!  - External wing/centerline carriage (`inBay == false`): realistic pylon + store drag and
//!    X-band corner-reflector RCS contribution (m^2).
//------------------------------------------------------------------------------------------------
class F35R_LoadoutCatalog
{
	static void EvaluateStore(string name, int storeType, bool inBay, int gunRounds, out float massKg, out float extCD0, out float extRcsM2)
	{
		massKg = 0.0;
		extCD0 = 0.0;
		extRcsM2 = 0.0;

		string u = name;
		u.ToUpper();

		// Gun pod (GPU-9/A w/ GAU-22/A 25mm, external centerline only on F-35B)
		if (storeType == COC_F35_WeaponsComponent.TYPE_GUN || u.Contains("GAU-22") || u.Contains("GUN"))
		{
			massKg = 160.0 + Math.Max(gunRounds, 0) * 0.26;
			if (!inBay)
			{
				extCD0 = 0.0022;
				extRcsM2 = 0.04; // LO faceted GPU-9/A centerline pod
			}
			return;
		}

		// Rocket pods (LAU-61 Hydra-70 / APKWS)
		if (storeType == COC_F35_WeaponsComponent.TYPE_ROCKET || u.Contains("HYDRA") || u.Contains("APKWS") || u.Contains("ROCKET"))
		{
			massKg = 110.0;
			if (!inBay)
			{
				extCD0 = 0.0035;
				extRcsM2 = 0.48;
			}
			return;
		}

		// Beyond-visual-range radar missiles
		if (u.Contains("METEOR"))
		{
			massKg = 190.0;
			if (!inBay) { extCD0 = 0.0024; extRcsM2 = 0.20; }
			return;
		}

		if (u.Contains("AIM-120") || u.Contains("AMRAAM") || storeType == COC_F35_WeaponsComponent.TYPE_RADAR)
		{
			// Distinguish anti-radiation & cruise missiles tagged as radar type
			if (u.Contains("AGM-88") || u.Contains("AARGM"))
			{
				massKg = 467.0;
				if (!inBay) { extCD0 = 0.0028; extRcsM2 = 0.32; }
				return;
			}
			if (u.Contains("JASSM") || u.Contains("LRASM") || u.Contains("AGM-158"))
			{
				massKg = 1021.0;
				if (!inBay) { extCD0 = 0.0040; extRcsM2 = 0.45; } // LO body + heavy pylon
				return;
			}
			massKg = 152.0;
			if (!inBay) { extCD0 = 0.0022; extRcsM2 = 0.18; }
			return;
		}

		// Within-visual-range IR missiles (external wingtip/outer pylons only on F-35B)
		if (u.Contains("ASRAAM") || u.Contains("AIM-132"))
		{
			massKg = 88.0;
			if (!inBay) { extCD0 = 0.0018; extRcsM2 = 0.12; }
			return;
		}

		if (u.Contains("AIM-9") || storeType == COC_F35_WeaponsComponent.TYPE_IR)
		{
			massKg = 85.0;
			if (!inBay) { extCD0 = 0.0018; extRcsM2 = 0.12; }
			return;
		}

		// Air-to-ground precision munitions, standoff glide weapons, SEAD & anti-ship
		if (u.Contains("GBU-32"))
		{
			massKg = 460.0;
			if (!inBay) { extCD0 = 0.0036; extRcsM2 = 0.55; }
			return;
		}

		if (u.Contains("GBU-12"))
		{
			massKg = 277.0;
			if (!inBay) { extCD0 = 0.0030; extRcsM2 = 0.42; }
			return;
		}

		if (u.Contains("GBU-38"))
		{
			massKg = 241.0;
			if (!inBay) { extCD0 = 0.0028; extRcsM2 = 0.38; }
			return;
		}

		if (u.Contains("PAVEWAY IV") || u.Contains("PW-IV") || u.Contains("PWIV"))
		{
			massKg = 232.0;
			if (!inBay) { extCD0 = 0.0029; extRcsM2 = 0.40; }
			return;
		}

		if (u.Contains("GBU-39") || u.Contains("GBU-53") || u.Contains("SDB") || u.Contains("STORMBREAKER"))
		{
			massKg = 580.0; // 4-pack BRU-61 rack
			if (!inBay) { extCD0 = 0.0032; extRcsM2 = 0.30; }
			return;
		}

		if (u.Contains("JSOW") || u.Contains("AGM-154"))
		{
			massKg = 497.0;
			if (!inBay) { extCD0 = 0.0026; extRcsM2 = 0.26; } // LO body + pylon
			return;
		}

		if (u.Contains("SPEAR"))
		{
			massKg = 100.0;
			if (!inBay) { extCD0 = 0.0020; extRcsM2 = 0.16; }
			return;
		}

		if (u.Contains("AARGM") || u.Contains("AGM-88"))
		{
			massKg = 467.0;
			if (!inBay) { extCD0 = 0.0028; extRcsM2 = 0.32; }
			return;
		}

		if (u.Contains("JASSM") || u.Contains("LRASM") || u.Contains("AGM-158"))
		{
			massKg = 1021.0;
			if (!inBay) { extCD0 = 0.0040; extRcsM2 = 0.45; }
			return;
		}

		// Default 500 lb class bomb fallback
		massKg = 250.0;
		if (!inBay)
		{
			extCD0 = 0.0030;
			extRcsM2 = 0.40;
		}
	}
}
