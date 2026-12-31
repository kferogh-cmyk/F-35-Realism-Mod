//------------------------------------------------------------------------------------------------
//! Dynamic F-35B Lightning II mass, multi-tank internal fuel CG, and full 3x3 inertia tensor
//! solver using the parallel-axis theorem.
//!
//! Reference geometry (Enfusion local frame: +X right, +Y up, +Z forward):
//!  - MAC = 4.60 m, MAC leading edge at Z_LE = +1.48 m -> 25% MAC = +0.33 m
//!  - Operating Empty Weight (w/ pilot): 14,729 kg (32,472 lb)
//!  - Empty CG: (0.0, 2.15, +0.38) (~23.9% MAC)
//!  - Empty inertia tensor (Stevens & Lewis positive Ixz = -int(z*y dm)):
//!      Ixx0 = 37,800 kg*m^2, Iyy0 = 158,400 kg*m^2, Izz0 = 184,200 kg*m^2, Ixz0 = 4,850 kg*m^2
//------------------------------------------------------------------------------------------------
class F35R_MassProperties
{
	static const float REF_EMPTY_MASS_KG = 14729.0;
	static const float MAC_LE_Z = 1.48;
	static const float EMPTY_CG_Y = 2.34;
	static const float EMPTY_CG_Z = 0.38;

	static const float BASE_IXX = 37800.0;
	static const float BASE_IYY = 158400.0;
	static const float BASE_IZZ = 184200.0;
	static const float BASE_IXZ = 4850.0;

	//------------------------------------------------------------------------------------------------
	//! Computes exact gross mass, live CG (m), %MAC, and parallel-axis inertia tensor (Ixx, Iyy,
	//! Izz, Ixz) from empty airframe, balanced 3-zone internal fuel tanks, and active weapons/tanks.
	static void Update(F35R_PhysicsState st, F35R_FlightModelComponent fm, COC_F35_WeaponsComponent weapons)
	{
		float emptyM = Math.Max(fm.GetEmptyMassKg(), 8000.0);
		float mac = Math.Max(fm.GetMeanChord(), 1.0);
		float emptyScale = emptyM / REF_EMPTY_MASS_KG;

		float fuelKg = Math.Clamp(st.m_fInternalFuelKg, 0.0, Math.Max(fm.GetMaxFuelKg(), 1.0));
		float f1 = fuelKg * 0.28; // forward fuselage saddle tank
		float f2 = fuelKg * 0.23; // left wing + carry-through
		float f3 = fuelKg * 0.23; // right wing + carry-through
		float f4 = fuelKg * 0.26; // aft fuselage saddle tank

		vector pEmpty = Vector(0.0, EMPTY_CG_Y, EMPTY_CG_Z);
		vector pF1 = Vector(0.0, 2.28, 1.55);
		vector pF2 = Vector(-1.65, 2.30, -0.25);
		vector pF3 = Vector(1.65, 2.30, -0.25);
		vector pF4 = Vector(0.0, 2.22, -2.10);

		float storesM = 0.0;
		float extCD0 = 0.0;
		float extFuel = 0.0;
		vector storesMom = vector.Zero;
		float stIxxO = 0.0;
		float stIyyO = 0.0;
		float stIzzO = 0.0;
		float stIxzO = 0.0;
		float asymRollKgM = 0.0;
		float asymYawArm = 0.0;

		if (weapons)
		{
			weapons.F35R_ComputeStoresInertiaAndCg(storesM, extCD0, extFuel, storesMom, stIxxO, stIyyO, stIzzO, stIxzO, asymRollKgM, asymYawArm);
		}

		float totalM = emptyM + fuelKg + storesM;
		vector sumMom = pEmpty * emptyM + pF1 * f1 + pF2 * f2 + pF3 * f3 + pF4 * f4 + storesMom;
		vector cg = sumMom * (1.0 / Math.Max(totalM, 1.0));

		// Start with empty + fuel + stores inertia about the aircraft origin (0,0,0), then shift to CG
		float ixxO = BASE_IXX * emptyScale + emptyM * (pEmpty[0] * pEmpty[0] + pEmpty[1] * pEmpty[1]);
		float iyyO = BASE_IYY * emptyScale + emptyM * (pEmpty[1] * pEmpty[1] + pEmpty[2] * pEmpty[2]);
		float izzO = BASE_IZZ * emptyScale + emptyM * (pEmpty[0] * pEmpty[0] + pEmpty[2] * pEmpty[2]);
		float ixzO = BASE_IXZ * emptyScale - emptyM * pEmpty[2] * pEmpty[1];

		AddPointInertiaOrigin(f1, pF1, ixxO, iyyO, izzO, ixzO);
		AddPointInertiaOrigin(f2, pF2, ixxO, iyyO, izzO, ixzO);
		AddPointInertiaOrigin(f3, pF3, ixxO, iyyO, izzO, ixzO);
		AddPointInertiaOrigin(f4, pF4, ixxO, iyyO, izzO, ixzO);

		ixxO = ixxO + stIxxO;
		iyyO = iyyO + stIyyO;
		izzO = izzO + stIzzO;
		ixzO = ixzO + stIxzO;

		// Parallel-axis shift from origin to live combined CG (note: in Enfusion axes, roll=Z, pitch=X, yaw=Y)
		float cx = cg[0];
		float cy = cg[1];
		float cz = cg[2];
		float ixx = ixxO - totalM * (cx * cx + cy * cy);
		float iyy = iyyO - totalM * (cy * cy + cz * cz);
		float izz = izzO - totalM * (cx * cx + cz * cz);
		float ixz = ixzO + totalM * cz * cy;

		// Guard positive-definiteness of inertia tensor
		st.m_fGrossMassKg = totalM;
		st.m_fStoresMassKg = storesM;
		st.m_fExternalFuelKg = extFuel;
		st.m_fExtCD0 = extCD0;
		st.m_fAsymRollMomentKgM = asymRollKgM;
		st.m_fAsymYawDragArm = asymYawArm;
		st.m_vCgLocal = cg;
		st.m_fCgMacPct = ((MAC_LE_Z - cz) / mac) * 100.0;
		st.m_fIxx = Math.Max(ixx, 22000.0);
		st.m_fIyy = Math.Max(iyy, 90000.0);
		st.m_fIzz = Math.Max(izz, 110000.0);
		st.m_fIxz = Math.Clamp(ixz, -18000.0, 18000.0);
	}

	//------------------------------------------------------------------------------------------------
	//! Accumulates a point mass inertia about the aircraft origin (0,0,0) in aircraft principal axes:
	//!  Ixx = roll (about Z), Iyy = pitch (about X), Izz = yaw (about Y), Ixz = -m * z * y (S&L).
	static void AddPointInertiaOrigin(float massKg, vector pos, inout float ixxO, inout float iyyO, inout float izzO, inout float ixzO)
	{
		if (massKg <= 0.0)
			return;

		float x = pos[0];
		float y = pos[1];
		float z = pos[2];
		ixxO = ixxO + massKg * (x * x + y * y);
		iyyO = iyyO + massKg * (y * y + z * z);
		izzO = izzO + massKg * (x * x + z * z);
		ixzO = ixzO - massKg * z * y;
	}
}
