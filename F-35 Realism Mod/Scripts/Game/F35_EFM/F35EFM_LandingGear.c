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
	float m_fWheelOmegaRadS;
	float m_fSlipRatio;
	float m_fBrakeTempC;

	// Cached ground plane queried ONCE per 60 Hz frame outside sub-steps
	bool m_bHasGroundHit;
	vector m_vGroundHitPos;
	vector m_vGroundHitNormal;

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
		m_fWheelOmegaRadS = 0.0;
		m_fSlipRatio = 0.0;
		m_fBrakeTempC = 25.0;
		m_bHasGroundHit = false;
		m_vGroundHitPos = vector.Zero;
		m_vGroundHitNormal = Vector(0.0, 1.0, 0.0);
	}

	float EvaluateOleoForce(float compM, float compRateMs)
	{
		float x = F35EFM_Math.Clamp(compM, 0.0, m_fMaxStrokeM * 0.96);
		float vol = F35EFM_Math.Max(m_fV0M3 - m_fPistonAreaM2 * x, m_fV0M3 * 0.14);
		float pressure = m_fP0Pa * F35EFM_Math.SafePow(m_fV0M3 / vol, 1.35);
		float tireRamp = F35EFM_Math.SmoothStep(0.0, 0.025, compM);
		float springN = (pressure - 101325.0) * m_fPistonAreaM2 * tireRamp;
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
		// Nose & Main gear tuned for ~55-60% static stroke at 18,000-19,500 kg and 4.5 m/s sink rate (<= 2 bounces)
		m_aStruts[STRUT_NOSE].Init(STRUT_NOSE, Vector(0.0, -0.75, 4.40), 1.00, 0.52, 0.0110, 1.65e6, 0.0085, 32000.0, 68000.0, 75000.0, true);
		m_aStruts[STRUT_LEFT].Init(STRUT_LEFT, Vector(-2.15, -0.75, -1.05), 1.00, 0.55, 0.0210, 2.05e6, 0.0175, 62000.0, 145000.0, 145000.0, false);
		m_aStruts[STRUT_RIGHT].Init(STRUT_RIGHT, Vector(2.15, -0.75, -1.05), 1.00, 0.55, 0.0210, 2.05e6, 0.0175, 62000.0, 145000.0, 145000.0, false);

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
			m_aStruts[i].m_bHasGroundHit = false;
			m_aStruts[i].m_vGroundHitPos = vector.Zero;
			m_aStruts[i].m_vGroundHitNormal = Vector(0.0, 1.0, 0.0);
		}
	}

	//! Executes ONCE per 60 Hz physics frame OUTSIDE the sub-step loop (3 traces total instead of 24).
	//! Caches (hitPos, hitNormal, hasHit) per strut for 480 Hz shadow ground-plane projection.
	void QueryGroundContacts(IEntity owner, BaseWorld world, vector mat[4], float dtTotal, bool gearDownCmd)
	{
		float targetGear = 0.0;
		if (gearDownCmd)
			targetGear = 1.0;
		m_fGearAnim01 = F35EFM_Math.SlewToward(m_fGearAnim01, targetGear, 0.28, dtTotal);

		if (m_fGearAnim01 < 0.85)
		{
			for (int k = 0; k < STRUT_COUNT; k++)
			{
				m_aStruts[k].m_bHasGroundHit = false;
			}
			return;
		}

		for (int i = 0; i < STRUT_COUNT; i++)
		{
			F35EFM_GearStrut s = m_aStruts[i];
			vector attachWorld = F35EFM_Math.TransformPointToWorld(s.m_vAttachBody, mat);
			vector downDirWorld = mat[1] * -1.0;
			float rayDist = s.m_fRestLenM + 0.65;

			m_TraceParam.Start = attachWorld;
			m_TraceParam.End = attachWorld + downDirWorld * rayDist;
			m_TraceParam.Exclude = owner;

			float frac = 1.0;
			if (world)
				frac = world.TraceMove(m_TraceParam, null);

			if (frac >= 0.999)
			{
				s.m_bHasGroundHit = false;
				continue;
			}

			s.m_bHasGroundHit = true;
			s.m_vGroundHitPos = attachWorld + downDirWorld * (frac * rayDist);
			if (F35EFM_Math.VectorLenSq(m_TraceParam.TraceNorm) > 0.1)
				s.m_vGroundHitNormal = F35EFM_Math.VectorNormalizeSafe(m_TraceParam.TraceNorm, Vector(0.0, 1.0, 0.0));
			else
				s.m_vGroundHitNormal = Vector(0.0, 1.0, 0.0);
		}
	}

	//! Evaluates oleo/tire forces at 480 Hz with ZERO raycasts by projecting the updated shadow
	//! strut/wheel coordinates onto the cached ground plane (hitPos, hitNormal).
	void StepSubstep(
		vector mat[4],
		vector velWorld,
		vector omegaBody,
		vector cgLocal,
		float steerInput,
		float brakeInput,
		float dtSub,
		out vector outForceBody,
		out vector outTorqueBody
	)
	{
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
		m_fNoseSteerRad = F35EFM_Math.SlewToward(m_fNoseSteerRad, steerInput * nwsMaxRad, 1.8, dtSub);
		vector velBody = F35EFM_Math.TransformDirToLocal(velWorld, mat);

		for (int i = 0; i < STRUT_COUNT; i++)
		{
			F35EFM_GearStrut s = m_aStruts[i];
			if (!s.m_bHasGroundHit)
			{
				s.m_bInContact = false;
				s.m_fNormalLoadN = 0.0;
				s.m_fPrevCompM = s.m_fCompressionM;
				s.m_fCompressionM = F35EFM_Math.SlewToward(s.m_fCompressionM, 0.0, 2.5, dtSub);
				s.m_fCompRateMs = 0.0;
				continue;
			}

			vector n = s.m_vGroundHitNormal;
			float cosTilt = F35EFM_Math.Max(F35EFM_Math.VectorDot(mat[1], n), 0.35);
			vector wheelExtLocal = Vector(s.m_vAttachBody[0], s.m_vAttachBody[1] - s.m_fRestLenM, s.m_vAttachBody[2]);
			vector wheelExtWorld = F35EFM_Math.TransformPointToWorld(wheelExtLocal, mat);
			float compM = -F35EFM_Math.VectorDot(wheelExtWorld - s.m_vGroundHitPos, n) / cosTilt;

			if (compM <= 0.0)
			{
				s.m_bInContact = false;
				s.m_fNormalLoadN = 0.0;
				s.m_fPrevCompM = s.m_fCompressionM;
				s.m_fCompressionM = F35EFM_Math.SlewToward(s.m_fCompressionM, 0.0, 2.5, dtSub);
				s.m_fCompRateMs = 0.0;
				continue;
			}

			s.m_bInContact = true;
			m_bWeightOnWheels = true;
			s.m_fPrevCompM = s.m_fCompressionM;
			float clampedComp = F35EFM_Math.Clamp(compM, 0.0, s.m_fMaxStrokeM);
			s.m_fCompressionM = clampedComp;

			// Exact kinematic closure rate at contact point from updated shadow velocity & omega
			vector rContact = Vector(s.m_vAttachBody[0], s.m_vAttachBody[1] - (s.m_fRestLenM - clampedComp), s.m_vAttachBody[2]) - cgLocal;
			vector vContactBody = velBody + F35EFM_Math.VectorCross(omegaBody, rContact);
			vector vContactWorld = F35EFM_Math.TransformDirToWorld(vContactBody, mat);
			float closureRate = -F35EFM_Math.VectorDot(vContactWorld, n) / cosTilt;
			s.m_fCompRateMs = F35EFM_Math.Clamp(closureRate, -15.0, 15.0);

			float fn = s.EvaluateOleoForce(clampedComp, s.m_fCompRateMs);
			s.m_fNormalLoadN = fn;

			// Ground tangent basis for tire cornering & braking forces
			vector fwdProj = mat[2] - n * F35EFM_Math.VectorDot(mat[2], n);
			vector fwdGround = F35EFM_Math.VectorNormalizeSafe(fwdProj, mat[2]);
			vector rightGround = F35EFM_Math.VectorNormalizeSafe(F35EFM_Math.VectorCross(n, fwdGround), mat[0]);

			float steerAng = 0.0;
			if (s.m_bSteerable)
				steerAng = m_fNoseSteerRad;

			float vx = F35EFM_Math.VectorDot(vContactWorld, rightGround);
			float vz = F35EFM_Math.VectorDot(vContactWorld, fwdGround);
			float cosS = Math.Cos(steerAng);
			float sinS = Math.Sin(steerAng);
			float vLat = vx * cosS - vz * sinS;
			float vLong = vx * sinS + vz * cosS;

			float muMax = 0.85;
			float maxTireF = muMax * fn;
			float fLat = -s.m_fCornerStiff * Math.Atan2(vLat, F35EFM_Math.Max(F35EFM_Math.Abs(vLong), 2.5));
			fLat = F35EFM_Math.Clamp(fLat, -maxTireF, maxTireF);

			// Wheel angular velocity, longitudinal slip ratio, anti-skid modulation & brake heat/fade
			float wheelR = 0.36;
			if (s.m_bSteerable)
				wheelR = 0.28;
			float vRef = F35EFM_Math.Max(F35EFM_Math.Abs(vLong), 0.5);
			float slip = (s.m_fWheelOmegaRadS * wheelR - vLong) / vRef;
			slip = F35EFM_Math.Clamp(slip, -1.0, 1.0);
			s.m_fSlipRatio = slip;

			float rollResist = -0.022 * fn * F35EFM_Math.Clamp(vLong / 1.5, -1.0, 1.0);
			float brakeMu = 0.0;
			float fade = F35EFM_Math.Lerp(1.0, 0.38, F35EFM_Math.SmoothStep(650.0, 1050.0, s.m_fBrakeTempC));
			if (!s.m_bSteerable)
			{
				float reqBrake = F35EFM_Math.Clamp01(brakeInput);
				// Anti-skid modulates brake pressure to keep |slip| near optimal 0.18
				float antiSkid = 1.0;
				if (F35EFM_Math.Abs(slip) > 0.22 && F35EFM_Math.Abs(vLong) > 4.0)
					antiSkid = F35EFM_Math.Clamp(1.0 - (F35EFM_Math.Abs(slip) - 0.22) * 2.5, 0.25, 1.0);
				brakeMu = reqBrake * 0.72 * fade * antiSkid;
				float brakeWorkW = brakeMu * fn * F35EFM_Math.Abs(vLong);
				float coolW = (s.m_fBrakeTempC - 25.0) * (18.0 + 4.5 * F35EFM_Math.Abs(vLong));
				s.m_fBrakeTempC = F35EFM_Math.Clamp(s.m_fBrakeTempC + (brakeWorkW * 0.00018 - coolW * 0.00045) * dtSub, 25.0, 1150.0);
			}
			float fBrake = -brakeMu * fn * F35EFM_Math.Clamp(vLong / 2.0, -1.0, 1.0);
			float fLong = F35EFM_Math.Clamp(rollResist + fBrake, -maxTireF, maxTireF);

			// Spin wheel toward rolling speed minus braking torque
			float omegaTgt = vLong / wheelR;
			if (!s.m_bSteerable && brakeInput > 0.05)
				omegaTgt *= F35EFM_Math.Clamp(1.0 - brakeMu * 0.35, 0.25, 1.0);
			s.m_fWheelOmegaRadS = F35EFM_Math.Lerp(s.m_fWheelOmegaRadS, omegaTgt, F35EFM_Math.Clamp01(dtSub * 14.0));

			float fGroundX = fLat * cosS + fLong * sinS;
			float fGroundZ = -fLat * sinS + fLong * cosS;
			vector fWorldStrut = n * fn + rightGround * fGroundX + fwdGround * fGroundZ;
			vector fStrut = F35EFM_Math.TransformDirToLocal(fWorldStrut, mat);

			outForceBody = outForceBody + fStrut;
			outTorqueBody = outTorqueBody + F35EFM_Math.VectorCross(rContact, fStrut);
		}
	}
}
