//! Clean-room F-35B EFM Layer 3: Dynamic Mass, 3D CG, Inertia Tensor, Fuel Tanks & Stores.
//! Because Enfusion has no runtime SetCenterOfMass(), the rigid-body CoM stays at a fixed
//! datum and this manager provides r_cg plus explicit gravity-offset torque:
//!   tau_cg = (r_cg - r_body) x (m * g_body)

class F35EFM_FuelTank
{
	int m_iId;
	float m_fCapacityKg;
	float m_fFuelKg;
	vector m_vPosBody;      // Tank CG in fixed body frame (m)
	int m_iBurnPriority;    // Lower burns first

	void Init(int id, float capacityKg, float initialKg, vector posBody, int priority)
	{
		m_iId = id;
		m_fCapacityKg = capacityKg;
		m_fFuelKg = F35EFM_Math.Clamp(initialKg, 0.0, capacityKg);
		m_vPosBody = posBody;
		m_iBurnPriority = priority;
	}
}

class F35EFM_StoreStation
{
	int m_iIndex;           // 0..10 mapping to v_store_01..v_store_11
	float m_fMassKg;
	vector m_vPosBody;
	float m_fExternalCD;    // Drag increment when attached and external
	bool m_bInBay;
	bool m_bAttached;

	void Init(int idx, float massKg, vector posBody, float externalCD, bool inBay, bool attached)
	{
		m_iIndex = idx;
		m_fMassKg = massKg;
		m_vPosBody = posBody;
		m_fExternalCD = externalCD;
		m_bInBay = inBay;
		m_bAttached = attached;
	}
}

class F35EFM_MassBalance
{
	static const float EMPTY_MASS_KG = 14700.0;
	static const float FUEL_MAX_KG = 6123.0;
	static const int TANK_COUNT = 5;
	static const int STORE_COUNT = 11;

	// Base empty inertia tensor (kg*m^2) about Enfusion body axes (+X pitch, +Y yaw, +Z roll)
	static const float IXX_EMPTY = 79500.0;  // Pitch axis
	static const float IYY_EMPTY = 91000.0;  // Yaw axis
	static const float IZZ_EMPTY = 17500.0;  // Roll axis
	static const float IYZ_EMPTY = -3200.0;  // Y-Z symmetry-plane product of inertia (twin tails high +Y, aft -Z)

	protected ref array<ref F35EFM_FuelTank> m_aTanks;
	protected ref array<ref F35EFM_StoreStation> m_aStores;

	float m_fTotalMassKg;
	float m_fTotalFuelKg;
	float m_fExternalStoreCD;
	vector m_vCgLocal;       // Dynamic CG offset from fixed body datum (m)
	float m_fIxx;            // Pitch inertia (Enfusion X)
	float m_fIyy;            // Yaw inertia (Enfusion Y)
	float m_fIzz;            // Roll inertia (Enfusion Z)
	float m_fIxy;
	float m_fIxz;
	float m_fIyz;

	// Cached symmetric 3x3 inverse inertia tensor (zero allocation hot-path solve)
	protected float m_fInvI00;
	protected float m_fInvI01;
	protected float m_fInvI02;
	protected float m_fInvI11;
	protected float m_fInvI12;
	protected float m_fInvI22;

	void F35EFM_MassBalance()
	{
		m_aTanks = new array<ref F35EFM_FuelTank>();
		m_aStores = new array<ref F35EFM_StoreStation>();

		for (int t = 0; t < TANK_COUNT; t++)
			m_aTanks.Insert(new F35EFM_FuelTank());
		for (int s = 0; s < STORE_COUNT; s++)
			m_aStores.Insert(new F35EFM_StoreStation());

		ResetDefaultLoadout();
	}

	void ResetDefaultLoadout()
	{
		// 5-tank F-35B fuel layout totaling 6,123 kg
		m_aTanks[0].Init(0, 1450.0, 1080.0, Vector(0.0, 0.20, 1.35), 1);     // Fwd fuselage
		m_aTanks[1].Init(1, 1323.0, 990.0, Vector(0.0, 0.25, -1.65), 1);     // Aft fuselage
		m_aTanks[2].Init(2, 1650.0, 1250.0, Vector(0.0, 0.15, -0.15), 2);    // Center saddle
		m_aTanks[3].Init(3, 850.0, 640.0, Vector(-2.35, 0.08, -0.45), 0);    // Left wing
		m_aTanks[4].Init(4, 850.0, 640.0, Vector(2.35, 0.08, -0.45), 0);     // Right wing

		// 11 weapon stations matching F35B_DCS.et v_store_01..v_store_11
		// Internal bays: 04, 05, 07, 08 (indices 3, 4, 6, 7)
		m_aStores[0].Init(0, 85.0, Vector(-4.95, 0.02, -0.95), 0.0022, false, false);
		m_aStores[1].Init(1, 240.0, Vector(-3.60, -0.35, -0.65), 0.0042, false, false);
		m_aStores[2].Init(2, 480.0, Vector(-2.45, -0.42, -0.45), 0.0068, false, false);
		m_aStores[3].Init(3, 152.0, Vector(-0.78, -0.45, 0.25), 0.0000, true, true);     // AIM-120D bay
		m_aStores[4].Init(4, 152.0, Vector(-0.42, -0.45, 0.25), 0.0000, true, true);     // AIM-120D bay
		m_aStores[5].Init(5, 290.0, Vector(0.00, -0.68, -0.15), 0.0055, false, false);   // Centerline gunpod
		m_aStores[6].Init(6, 152.0, Vector(0.42, -0.45, 0.25), 0.0000, true, true);      // AIM-120D bay
		m_aStores[7].Init(7, 152.0, Vector(0.78, -0.45, 0.25), 0.0000, true, true);      // AIM-120D bay
		m_aStores[8].Init(8, 480.0, Vector(2.45, -0.42, -0.45), 0.0068, false, false);
		m_aStores[9].Init(9, 240.0, Vector(3.60, -0.35, -0.65), 0.0042, false, false);
		m_aStores[10].Init(10, 85.0, Vector(4.95, 0.02, -0.95), 0.0022, false, false);

		Recompute(0.0);
	}

	void SetStoreAttached(int stationIndex, bool attached, float massKg, float externalCD)
	{
		if (stationIndex < 0 || stationIndex >= STORE_COUNT)
			return;
		F35EFM_StoreStation st = m_aStores[stationIndex];
		st.m_bAttached = attached;
		if (massKg >= 0.0)
			st.m_fMassKg = massKg;
		if (externalCD >= 0.0)
			st.m_fExternalCD = externalCD;
		Recompute(0.0);
	}

	void SetTotalFuelKg(float fuelKg)
	{
		float target = F35EFM_Math.Clamp(fuelKg, 0.0, FUEL_MAX_KG);
		float frac = target / FUEL_MAX_KG;
		for (int i = 0; i < TANK_COUNT; i++)
		{
			m_aTanks[i].m_fFuelKg = m_aTanks[i].m_fCapacityKg * frac;
		}
		Recompute(0.0);
	}

	void BurnFuel(float fuelFlowKgS, float leakKgS, float dt)
	{
		float toBurn = (fuelFlowKgS + leakKgS) * dt;
		if (toBurn <= 0.0)
			return;

		// Sequenced CG-preserving burn: wing tanks first (priority 0), then fwd/aft paired (1), then center (2)
		for (int prio = 0; prio <= 2; prio++)
		{
			if (toBurn <= 0.0)
				break;
			float available = 0.0;
			for (int i = 0; i < TANK_COUNT; i++)
			{
				if (m_aTanks[i].m_iBurnPriority == prio && m_aTanks[i].m_fFuelKg > 0.0)
					available += m_aTanks[i].m_fFuelKg;
			}
			if (available <= 0.0)
				continue;
			float burnNow = F35EFM_Math.Min(toBurn, available);
			float ratio = burnNow / available;
			for (int j = 0; j < TANK_COUNT; j++)
			{
				if (m_aTanks[j].m_iBurnPriority == prio && m_aTanks[j].m_fFuelKg > 0.0)
					m_aTanks[j].m_fFuelKg = F35EFM_Math.Max(0.0, m_aTanks[j].m_fFuelKg * (1.0 - ratio));
			}
			toBurn -= burnNow;
		}
	}

	//! Recomputes total mass, 3D CG relative to fixed body datum, and inertia tensor.
	void Recompute(float gearAnim01)
	{
		float totalMass = EMPTY_MASS_KG;
		vector mrSum = Vector(0.0, 0.0, EMPTY_MASS_KG * 0.0);
		float fuelSum = 0.0;
		float cdSum = 0.0;

		for (int t = 0; t < TANK_COUNT; t++)
		{
			F35EFM_FuelTank tank = m_aTanks[t];
			totalMass += tank.m_fFuelKg;
			fuelSum += tank.m_fFuelKg;
			mrSum = mrSum + tank.m_vPosBody * tank.m_fFuelKg;
		}

		for (int s = 0; s < STORE_COUNT; s++)
		{
			F35EFM_StoreStation st = m_aStores[s];
			if (!st.m_bAttached)
				continue;
			totalMass += st.m_fMassKg;
			mrSum = mrSum + st.m_vPosBody * st.m_fMassKg;
			if (!st.m_bInBay)
				cdSum += st.m_fExternalCD;
		}

		// Slight downward CG shift when landing gear is extended
		mrSum = mrSum + Vector(0.0, -0.05 * gearAnim01 * 480.0, 0.02 * gearAnim01 * 480.0);

		m_fTotalMassKg = totalMass;
		m_fTotalFuelKg = fuelSum;
		m_fExternalStoreCD = cdSum;
		m_vCgLocal = mrSum * (1.0 / F35EFM_Math.Max(totalMass, 1.0));

		// Parallel-axis theorem for dynamic 3x3 inertia tensor
		float ixx = IXX_EMPTY;
		float iyy = IYY_EMPTY;
		float izz = IZZ_EMPTY;
		float ixy = 0.0;
		float ixz = 0.0;
		float iyz = IYZ_EMPTY;

		for (int t2 = 0; t2 < TANK_COUNT; t2++)
		{
			F35EFM_FuelTank tk = m_aTanks[t2];
			vector d = tk.m_vPosBody - m_vCgLocal;
			ixx += tk.m_fFuelKg * (d[1] * d[1] + d[2] * d[2]);
			iyy += tk.m_fFuelKg * (d[0] * d[0] + d[2] * d[2]);
			izz += tk.m_fFuelKg * (d[0] * d[0] + d[1] * d[1]);
			ixy += tk.m_fFuelKg * d[0] * d[1];
			ixz += tk.m_fFuelKg * d[0] * d[2];
			iyz += tk.m_fFuelKg * d[1] * d[2];
		}

		for (int s2 = 0; s2 < STORE_COUNT; s2++)
		{
			F35EFM_StoreStation st2 = m_aStores[s2];
			if (!st2.m_bAttached)
				continue;
			vector ds = st2.m_vPosBody - m_vCgLocal;
			ixx += st2.m_fMassKg * (ds[1] * ds[1] + ds[2] * ds[2]);
			iyy += st2.m_fMassKg * (ds[0] * ds[0] + ds[2] * ds[2]);
			izz += st2.m_fMassKg * (ds[0] * ds[0] + ds[1] * ds[1]);
			ixy += st2.m_fMassKg * ds[0] * ds[1];
			ixz += st2.m_fMassKg * ds[0] * ds[2];
			iyz += st2.m_fMassKg * ds[1] * ds[2];
		}

		m_fIxx = ixx;
		m_fIyy = iyy;
		m_fIzz = izz;
		m_fIxy = ixy;
		m_fIxz = ixz;
		m_fIyz = iyz;

		// Build symmetric 3x3 inertia matrix and cache its exact inverse
		float a00 = m_fIxx;
		float a11 = m_fIyy;
		float a22 = m_fIzz;
		float a01 = -m_fIxy;
		float a02 = -m_fIxz;
		float a12 = -m_fIyz;

		float c00 = a11 * a22 - a12 * a12;
		float c01 = a02 * a12 - a01 * a22;
		float c02 = a01 * a12 - a02 * a11;
		float c11 = a00 * a22 - a02 * a02;
		float c12 = a01 * a02 - a00 * a12;
		float c22 = a00 * a11 - a01 * a01;
		float det = a00 * c00 + a01 * c01 + a02 * c02;

		if (det > 1.0e6)
		{
			float invDet = 1.0 / det;
			m_fInvI00 = c00 * invDet;
			m_fInvI01 = c01 * invDet;
			m_fInvI02 = c02 * invDet;
			m_fInvI11 = c11 * invDet;
			m_fInvI12 = c12 * invDet;
			m_fInvI22 = c22 * invDet;
		}
		else
		{
			m_fInvI00 = 1.0 / F35EFM_Math.Max(a00, 1.0);
			m_fInvI01 = 0.0;
			m_fInvI02 = 0.0;
			m_fInvI11 = 1.0 / F35EFM_Math.Max(a11, 1.0);
			m_fInvI12 = 0.0;
			m_fInvI22 = 1.0 / F35EFM_Math.Max(a22, 1.0);
		}
	}

	//! Multiplies the full symmetric 3x3 inertia tensor by omegaBody (zero heap allocations).
	vector MulInertia(vector omegaBody)
	{
		float a01 = -m_fIxy;
		float a02 = -m_fIxz;
		float a12 = -m_fIyz;
		return Vector(
			m_fIxx * omegaBody[0] + a01 * omegaBody[1] + a02 * omegaBody[2],
			a01 * omegaBody[0] + m_fIyy * omegaBody[1] + a12 * omegaBody[2],
			a02 * omegaBody[0] + a12 * omegaBody[1] + m_fIzz * omegaBody[2]
		);
	}

	//! Applies the cached inverse 3x3 inertia tensor to torqueBody (zero heap allocations).
	vector SolveInvInertia(vector torqueBody)
	{
		return Vector(
			m_fInvI00 * torqueBody[0] + m_fInvI01 * torqueBody[1] + m_fInvI02 * torqueBody[2],
			m_fInvI01 * torqueBody[0] + m_fInvI11 * torqueBody[1] + m_fInvI12 * torqueBody[2],
			m_fInvI02 * torqueBody[0] + m_fInvI12 * torqueBody[1] + m_fInvI22 * torqueBody[2]
		);
	}

	int GetStoreCount()
	{
		return STORE_COUNT;
	}

	F35EFM_StoreStation GetStore(int idx)
	{
		if (idx < 0 || idx >= STORE_COUNT)
			return null;
		return m_aStores[idx];
	}

	float GetTankFuelKg(int idx)
	{
		if (idx < 0 || idx >= TANK_COUNT)
			return 0.0;
		return m_aTanks[idx].m_fFuelKg;
	}

	float GetTankCapacityKg(int idx)
	{
		if (idx < 0 || idx >= TANK_COUNT)
			return 0.0;
		return m_aTanks[idx].m_fCapacityKg;
	}

	//! Transfers external drop-tank fuel into internal tanks (reverse burn priority: center -> fwd/aft -> wings).
	//! Returns actual kg accepted.
	float AddFuelReverse(float addKg)
	{
		if (addKg <= 0.0)
			return 0.0;

		float remaining = addKg;
		for (int prio = 2; prio >= 0; prio--)
		{
			if (remaining <= 0.0)
				break;
			float space = 0.0;
			for (int i = 0; i < TANK_COUNT; i++)
			{
				if (m_aTanks[i].m_iBurnPriority == prio)
					space += F35EFM_Math.Max(0.0, m_aTanks[i].m_fCapacityKg - m_aTanks[i].m_fFuelKg);
			}
			if (space <= 0.0)
				continue;
			float fillNow = F35EFM_Math.Min(remaining, space);
			float ratio = fillNow / space;
			for (int j = 0; j < TANK_COUNT; j++)
			{
				if (m_aTanks[j].m_iBurnPriority == prio)
				{
					float tankSpace = F35EFM_Math.Max(0.0, m_aTanks[j].m_fCapacityKg - m_aTanks[j].m_fFuelKg);
					m_aTanks[j].m_fFuelKg = F35EFM_Math.Min(m_aTanks[j].m_fCapacityKg, m_aTanks[j].m_fFuelKg + tankSpace * ratio);
				}
			}
			remaining -= fillNow;
		}
		Recompute(0.0);
		return addKg - remaining;
	}

	void DrainFuelDump(float dumpKg)
	{
		if (dumpKg <= 0.0)
			return;
		BurnFuel(dumpKg, 0.0, 1.0);
		Recompute(0.0);
	}

	//! Explicit gravity-offset torque compensating for fixed Enfusion rigid-body CoM:
	//! tau_cg = (r_cg - r_body) x (m * g_body)
	vector ComputeGravityOffsetTorque(vector gravityBody)
	{
		return F35EFM_Math.VectorCross(m_vCgLocal, gravityBody * m_fTotalMassKg);
	}
}
