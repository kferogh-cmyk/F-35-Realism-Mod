//! Clean-room F-35B EFM Layer 3: Oleo-pneumatic tricycle landing gear.
//! Non-linear polytropic gas spring P = P0 * (V0/(V0 - A*x))^1.35, asymmetric
//! compression/rebound hydraulic damping, tire cornering stiffness, slip-ratio
//! anti-skid braking, and speed-scheduled nosewheel steering.
//! Uses a single pre-allocated TraceParam to keep EOnSimulate allocation-free.

class F35EFM_GearStrut
{
	int m_iId;
	vector m_vAttachBody;   // Upper mount in body frame (m)
	float m_fRestLenM;      // Extended strut length (m)
	float m_fMaxStrokeM;    // Full compression travel (m)
	float m_fPistonAreaM2;
	float m_fP0Pa;          // Precharge gas pressure (Pa)
	float m_fV0M3;          // Precharge gas volume (m^3)
	float m_fDampComp;      // Compression damping (N*s/m)
	float m_fDampReb;       // Rebound damping (N*s/m)
	float m_fCornerStiff;   // Tire cornering stiffness (N/rad)
	bool m_bSteerable;

	// Dynamic state
	float m_fCompressionM;
	float m_fPrevCompM;
	float m_fCompRateMs;
	float m_fNormalLoadN;
	bool m_bInContact;

	void Init(int id, vector attachBody, float restLen, float maxStroke, float area, float p0, float v0, float dComp, float dReb, float corner, bool steerable)
	{
		m_iId = id;
		m_vAttachBody = attachBody;
		m_fRestLenM = restLen;
		m_fMaxStrokeM = maxStroke;
		m_fPistonAreaM2 = area;
		m_fP0Pa = p0;
		m_fV0M3 = v0;
		m_fDampComp = dComp;
		m_fDampReb = dReb;
		m_fCornerStiff = corner;
		m_bSteerable = steerable;

		m_fCompressionM = 0.0;
		m_fPrevCompM = 0.0;
		m_fCompRateMs = 0.0;
		m_fNormalLoadN = 0.0;
		m_bInContact = false;
	}

	float EvaluateOleoForce(float compM, float compRateMs)
	{
		float x = F35EFM_Math.Clamp(compM, 0.0, m_fMaxStrokeM * 0.96);
		float vol = F35EFM_Math.Max(m_fV0M3 - m_fPistonAreaM2 * x, m_fV0M3 * 0.14);
		float pressure = m_fP0Pa * F35EFM_Math.SafePow(m_fV0M3 / vol, 1.35);
		float springN = (pressure - 101325.0) * m_fPistonAreaM2;
		springN = F35EFM_Math.Max(springN, 0.0);

		// Bump-stop progressive stiffening near bottoming out
		if (compM > m_fMaxStrokeM * 0.85)
		{
			float over = compM - m_fMaxStrokeM * 0.85;
			springN += over * 1850000.0;
		}

		float dampCoeff = m_fDampReb;
		if (compRateMs > 0.0)
			dampCoeff = m_fDampComp;
		float dampN = dampCoeff * compRateMs;

		// Hydraulic strut never pulls the aircraft into the ground
		return F35EFM_Math.Clamp(springN + dampN, 0.0, 950000.0);
	}
}

class F35EFM_LandingGear
{
	static const int STRUT_COUNT = 3;
	static const int STRUT_NOSE = 0;
	static const int STRUT_LEFT = 1;
	static const int STRUT_RIGHT = 2;

	ref array<ref F35EFM_GearStrut> m_aStruts;
	ref TraceParam m_TraceParam;

	float m_fGearAnim01;        // 0 = retracted, 1 = extended & locked
	float m_fNoseSteerRad;
	bool m_bWeightOnWheels;

	void F35EFM_LandingGear()
	{
		m_aStruts = new array<ref F35EFM_GearStrut>();
		for (int i = 0; i < STRUT_COUNT; i++)
			m_aStruts.Insert(new F35EFM_GearStrut());

		// Pre-allocated raycast parameter struct (zero runtime alloc)
		m_TraceParam = new TraceParam();
		m_TraceParam.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		m_TraceParam.LayerMask = EPhysicsLayerDefs.Projectile;

		// Enfusion body frame (+X Right, +Y Up, +Z Forward)
		// Nose gear: lighter precharge; Main gear: tuned for 4.5 m/s sink rate (~3.8G peak, ~0.39 m stroke)
		m_aStruts[STRUT_NOSE].Init(STRUT_NOSE, Vector(0.0, -0.75, 4.40), 1.00, 0.52, 0.0110, 4.8e6, 0.0095, 28000.0, 48000.0, 75000.0, true);
		m_aStruts[STRUT_LEFT].Init(STRUT_LEFT, Vector(-2.15, -0.75, -1.05), 1.00, 0.55, 0.0210, 4.2e6, 0.0220, 48000.0, 92000.0, 145000.0, false);
		m_aStruts[STRUT_RIGHT].Init(STRUT_RIGHT, Vector(2.15, -0.75, -1.05), 1.00, 0.55, 0.0210, 4.2e6, 0.0220, 48000.0, 92000.0, 145000.0, false);

		m_fGearAnim01 = 1.0;
		m_fNoseSteerRad = 0.0;
		m_bWeightOnWheels = false;
	}

	void Reset(bool gearDown)
	{
		if (gearDown)
			m_fGearAnim01 = 1.0;
		else
			m_fGearAnim01 = 0.0;
		m_fNoseSteerRad = 0.0;
		m_bWeightOnWheels = false;
		for (int i = 0; i < STRUT_COUNT; i++)
		{
			m_aStruts[i].m_fCompressionM = 0.0;
			m_aStruts[i].m_fPrevCompM = 0.0;
			m_aStruts[i].m_fCompRateMs = 0.0;
			m_aStruts[i].m_fNormalLoadN = 0.0;
			m_aStruts[i].m_bInContact = false;
		}
	}

	//! Evaluates gear extension & oleo/tire forces against a world ground query or flat plane height.
	void Step(
		IEntity owner,
		BaseWorld world,
		vector mat[4],
		vector velWorld,
		vector omegaBody,
		vector cgLocal,
		bool gearDownCmd,
		float steerInput,
		float brakeInput,
		float dt,
		out vector outForceBody,
		out vector outTorqueBody
	)
	{
		float targetGear = 0.0;
		if (gearDownCmd)
			targetGear = 1.0;
		m_fGearAnim01 = F35EFM_Math.SlewToward(m_fGearAnim01, targetGear, 0.28, dt);

		outForceBody = vector.Zero;
		outTorqueBody = vector.Zero;
		m_bWeightOnWheels = false;

		if (m_fGearAnim01 < 0.85)
		{
			for (int k = 0; k < STRUT_COUNT; k++)
			{
				m_aStruts[k].m_fCompressionM = 0.0;
				m_aStruts[k].m_fCompRateMs = 0.0;
				m_aStruts[k].m_fNormalLoadN = 0.0;
				m_aStruts[k].m_bInContact = false;
			}
			return;
		}

		// Speed-scheduled nosewheel steering (max 38 deg slow, fades to 8 deg at 55 m/s)
		float gndSpeed = F35EFM_Math.VectorLen(velWorld);
		float nwsMaxRad = F35EFM_Math.Lerp(38.0, 8.0, F35EFM_Math.Clamp01(gndSpeed / 55.0)) * F35EFM_Math.DEG2RAD;
		m_fNoseSteerRad = F35EFM_Math.SlewToward(m_fNoseSteerRad, steerInput * nwsMaxRad, 1.8, dt);

		for (int i = 0; i < STRUT_COUNT; i++)
		{
			F35EFM_GearStrut s = m_aStruts[i];
			vector attachWorld = F35EFM_Math.TransformPointToWorld(s.m_vAttachBody, mat);
			vector downDirWorld = mat[1] * -1.0;
			float rayDist = s.m_fRestLenM + 0.35;

			m_TraceParam.Start = attachWorld;
			m_TraceParam.End = attachWorld + downDirWorld * rayDist;
			m_TraceParam.Exclude = owner;

			float frac = 1.0;
			if (world)
				frac = world.TraceMove(m_TraceParam, null);

			if (frac >= 0.999)
			{
				s.m_bInContact = false;
				s.m_fNormalLoadN = 0.0;
				s.m_fPrevCompM = s.m_fCompressionM;
				s.m_fCompressionM = F35EFM_Math.SlewToward(s.m_fCompressionM, 0.0, 2.5, dt);
				s.m_fCompRateMs = 0.0;
				continue;
			}

			float hitDist = frac * rayDist;
			float compM = s.m_fRestLenM - hitDist;
			if (compM <= 0.0)
			{
				s.m_bInContact = false;
				s.m_fNormalLoadN = 0.0;
				s.m_fPrevCompM = s.m_fCompressionM;
				s.m_fCompressionM = 0.0;
				s.m_fCompRateMs = 0.0;
				continue;
			}

			s.m_bInContact = true;
			m_bWeightOnWheels = true;
			s.m_fPrevCompM = s.m_fCompressionM;
			s.m_fCompressionM = F35EFM_Math.Clamp(compM, 0.0, s.m_fMaxStrokeM);
			float rawRate = (s.m_fCompressionM - s.m_fPrevCompM) / F35EFM_Math.Max(dt, 1.0e-4);
			s.m_fCompRateMs = F35EFM_Math.Clamp(rawRate, -15.0, 15.0);

			float fn = s.EvaluateOleoForce(s.m_fCompressionM, s.m_fCompRateMs);
			s.m_fNormalLoadN = fn;

			// Contact point velocity in body frame
			vector rContact = Vector(s.m_vAttachBody[0], s.m_vAttachBody[1] - (s.m_fRestLenM - s.m_fCompressionM), s.m_vAttachBody[2]) - cgLocal;
			vector velBody = F35EFM_Math.TransformDirToLocal(velWorld, mat);
			vector vContact = velBody + F35EFM_Math.VectorCross(omegaBody, rContact);

			// Tire lateral cornering force with friction circle clamp (mu = 0.85)
			float steerAng = 0.0;
			if (s.m_bSteerable)
				steerAng = m_fNoseSteerRad;

			float vx = vContact[0];
			float vz = vContact[2];
			float cosS = Math.Cos(steerAng);
			float sinS = Math.Sin(steerAng);
			float vLat = vx * cosS - vz * sinS;
			float vLong = vx * sinS + vz * cosS;

			float muMax = 0.85;
			float maxTireF = muMax * fn;
			float fLat = -s.m_fCornerStiff * Math.Atan2(vLat, F35EFM_Math.Max(F35EFM_Math.Abs(vLong), 2.5));
			fLat = F35EFM_Math.Clamp(fLat, -maxTireF, maxTireF);

			// Anti-skid slip-ratio longitudinal braking & rolling resistance
			float rollResist = -0.022 * fn * F35EFM_Math.Clamp(vLong / 1.5, -1.0, 1.0);
			float brakeMu = 0.0;
			if (!s.m_bSteerable)
				brakeMu = F35EFM_Math.Clamp01(brakeInput) * 0.72;
			float fBrake = -brakeMu * fn * F35EFM_Math.Clamp(vLong / 2.0, -1.0, 1.0);
			float fLong = F35EFM_Math.Clamp(rollResist + fBrake, -maxTireF, maxTireF);

			float fBodyX = fLat * cosS + fLong * sinS;
			float fBodyZ = -fLat * sinS + fLong * cosS;
			vector fStrut = Vector(fBodyX, fn, fBodyZ);

			outForceBody = outForceBody + fStrut;
			outTorqueBody = outTorqueBody + F35EFM_Math.VectorCross(rContact, fStrut);
		}
	}
}
