//------------------------------------------------------------------------------------------------
//! Independent 3-strut oleo-pneumatic landing gear, brush/Pacejka-lite tire friction ellipse,
//! ABS carbon wheel brakes, differential toe-brakes, and 5-point structural hull contact solver.
//! Zero calls to Driftusy WheelForce, AutoGear, CrashCheck, or BellySlide.
//------------------------------------------------------------------------------------------------
class F35R_LandingGearEngine
{
	protected ref TraceParam m_Trace;
	protected IEntity m_ExcludeOwner;

	//------------------------------------------------------------------------------------------------
	protected bool TraceFilter(notnull IEntity e, vector start = "0 0 0", vector dir = "0 0 0")
	{
		if (e == m_ExcludeOwner)
			return false;

		IEntity parent = e.GetParent();
		while (parent)
		{
			if (parent == m_ExcludeOwner)
				return false;
			parent = parent.GetParent();
		}

		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void EnsureTrace()
	{
		if (m_Trace)
			return;

		m_Trace = new TraceParam();
		m_Trace.Flags = TraceFlags.ENTS | TraceFlags.WORLD | TraceFlags.OCEAN;
		m_Trace.LayerMask = EPhysicsLayerDefs.VehicleCast;
	}

	//------------------------------------------------------------------------------------------------
	//! Updates landing gear actuator kinematics (pilot-commanded only, WoW squat-switch interlocked)
	//! and samples ground elevation directly beneath the aircraft CG.
	void StepGearActuatorsAndGround(IEntity owner, F35R_PhysicsState st, float gearTimeS, float dt)
	{
		EnsureTrace();
		m_ExcludeOwner = owner;

		st.m_iTraceTick = st.m_iTraceTick + 1;
		if (st.m_iTraceTick >= 3 || st.m_fAglM < 35.0)
		{
			st.m_iTraceTick = 0;
			m_Trace.Start = st.m_vPos + Vector(0.0, 2.0, 0.0);
			m_Trace.End = st.m_vPos - Vector(0.0, 420.0, 0.0);
			float frac = owner.GetWorld().TraceMove(m_Trace, TraceFilter);
			if (frac < 1.0)
			{
				st.m_fGroundY = st.m_vPos[1] + 2.0 - frac * 422.0;
				if (m_Trace.TraceNorm.LengthSq() > 0.1)
					st.m_vGroundNormal = m_Trace.TraceNorm;
				else
					st.m_vGroundNormal = vector.Up;
			}
			else
			{
				st.m_fGroundY = Math.Max(owner.GetWorld().GetSurfaceY(st.m_vPos[0], st.m_vPos[2]), 0.0);
				st.m_vGroundNormal = vector.Up;
			}
		}
		st.m_fAglM = st.m_vPos[1] - st.m_fGroundY;

		// WoW squat-switch prevents retracting gear on the ground
		bool wantUp = st.m_bGearUpCmd && !st.m_bWeightOnWheels;
		float rate = dt / Math.Max(gearTimeS, 0.5);
		if (wantUp)
			st.m_fGearAnim = Math.Min(1.0, st.m_fGearAnim + rate);
		else
			st.m_fGearAnim = Math.Max(0.0, st.m_fGearAnim - rate);
	}

	//------------------------------------------------------------------------------------------------
	//! Evaluates a single oleo-pneumatic strut + Pacejka-lite tire friction ellipse.
	protected void StepSingleStrut(
		IEntity owner,
		F35R_PhysicsState st,
		vector wheelLocal,
		float loadShare,
		float strokeM,
		float steerRad,
		float brakeScale,
		float subDt,
		out float outComp01,
		out float outSlip,
		inout vector fWorldSum,
		inout vector mBodySum)
	{
		outComp01 = 0.0;
		outSlip = 0.0;

		vector top = owner.CoordToParent(wheelLocal + Vector(0.0, strokeM, 0.0));
		vector bottom = owner.CoordToParent(wheelLocal - Vector(0.0, 0.04, 0.0));
		float rayLen = strokeM + 0.04;

		m_Trace.Start = top;
		m_Trace.End = bottom;
		float frac = owner.GetWorld().TraceMove(m_Trace, TraceFilter);
		if (frac >= 1.0)
			return;

		st.m_bWeightOnWheels = true;
		float compM = Math.Clamp(rayLen * (1.0 - frac), 0.0, strokeM);
		outComp01 = compM / Math.Max(strokeM, 0.05);

		vector gNorm = m_Trace.TraceNorm;
		if (gNorm.LengthSq() < 0.1)
			gNorm = vector.Up;

		float massShare = st.m_fGrossMassKg * loadShare;
		float staticComp = 0.12;
		float k0 = (massShare * 9.81) / staticComp;
		// Progressive polytropic nitrogen gas spring
		float fSpring = k0 * compM * (1.0 + 1.8 * outComp01 * outComp01);

		// Contact velocity from body CG velocity + rotational velocity at offset
		vector rContactBody = wheelLocal + Vector(0.0, compM, 0.0) - st.m_vCgLocal;
		vector vAtBody = st.m_vVelBody + st.StationRotVelBody(rContactBody);
		vector vAtWorld = st.BodyToWorld(vAtBody);

		float nDotUp = Math.Max(vector.Dot(st.m_vUp, gNorm), 0.30);
		float vComp = -vector.Dot(vAtWorld, gNorm) / nDotUp;

		// Asymmetric hydraulic compression/rebound damping with low-FPS stability clamp
		float cBase = 2.0 * 0.68 * Math.Sqrt(k0 * massShare);
		if (vComp < 0.0)
			cBase = cBase * 0.55;
		float cCap = 0.45 * massShare / Math.Max(subDt, 0.002);
		float cEff = Math.Min(cBase, cCap);

		float fn = Math.Clamp(fSpring + cEff * vComp, 0.0, st.m_fGrossMassKg * 9.81 * 4.5);

		// Wheel tangent axes (steered for nose strut)
		vector wFwd = st.m_vFwd;
		vector wRight = st.m_vRight;
		if (Math.AbsFloat(steerRad) > 0.0001)
		{
			float cs = Math.Cos(steerRad);
			float sn = Math.Sin(steerRad);
			vector f2 = wFwd * cs + wRight * sn;
			wRight = wRight * cs - wFwd * sn;
			wFwd = f2;
		}

		float vLong = vector.Dot(vAtWorld, wFwd);
		float vLat = vector.Dot(vAtWorld, wRight);
		float slipRad = Math.Atan2(vLat, Math.AbsFloat(vLong) + 0.6);
		outSlip = Math.Clamp(Math.AbsFloat(slipRad), 0.0, 1.0);

		// Brush / Pacejka-lite lateral cornering force
		float latCap = 0.92 * fn;
		float fLatRaw = -Math.Sin(1.45 * Math.Atan2(2.8 * slipRad, 1.0)) * latCap;
		float fLatStab = Math.Clamp(-vLat * massShare * 0.38 / Math.Max(subDt, 0.004), -latCap, latCap);
		float fLat = fLatRaw * 0.65 + fLatStab * 0.35;

		// Rolling resistance + anti-skid carbon wheel brakes
		float muRoll = 0.018;
		float muEff = muRoll;
		if (brakeScale > 0.01)
		{
			float absMod = 1.0 - 0.15 * Math.Clamp(outSlip - 0.2, 0.0, 1.0);
			muEff = muRoll + 0.72 * brakeScale * absMod;
		}

		float fLongCap = muEff * fn;
		float vPlanar = Math.Sqrt(vLong * vLong + vLat * vLat);
		float fLong;
		if (brakeScale > 0.05 && vPlanar < 0.35)
		{
			// Static parking stiction clamp prevents creep on ramps
			fLong = Math.Clamp(-vLong * massShare * 0.45 / Math.Max(subDt, 0.004), -fLongCap, fLongCap);
			fLat = Math.Clamp(-vLat * massShare * 0.45 / Math.Max(subDt, 0.004), -latCap, latCap);
		}
		else
		{
			fLong = -Math.Clamp(vLong * 3.5, -1.0, 1.0) * fLongCap;
		}

		// Combined friction ellipse clamp
		float maxPlanar = Math.Max(muEff, 0.92) * fn;
		float planarMag = Math.Sqrt(fLong * fLong + fLat * fLat);
		if (planarMag > maxPlanar && planarMag > 1.0)
		{
			float s = maxPlanar / planarMag;
			fLong = fLong * s;
			fLat = fLat * s;
		}

		vector fWorld = st.m_vUp * fn + wRight * fLat + wFwd * fLong;
		fWorldSum = fWorldSum + fWorld;
		vector fBody = st.WorldToBody(fWorld);
		mBodySum = mBodySum + F35R_PhysicsState.ForceToMomentBody(rContactBody, fBody);
	}

	//------------------------------------------------------------------------------------------------
	//! Checks 5 structural extremities for belly landings, tailstrikes, wingtip strikes, and crash damage.
	protected void StepHullContact(
		IEntity owner,
		COC_F35_FlightComponent bridge,
		F35R_PhysicsState st,
		vector ptLocal,
		float subDt,
		inout vector fWorldSum,
		inout vector mBodySum,
		inout bool anyBelly,
		inout float maxSinkHit)
	{
		vector ptWorld = owner.CoordToParent(ptLocal);
		float surfY = Math.Max(owner.GetWorld().GetSurfaceY(ptWorld[0], ptWorld[2]), 0.0);
		float pen = surfY - ptWorld[1];
		if (pen <= 0.0)
			return;

		anyBelly = true;
		vector offset = ptLocal - st.m_vCgLocal;
		vector vWorld = st.BodyToWorld(st.m_vVelBody + st.StationRotVelBody(offset));
		float sink = Math.Max(0.0, -vWorld[1]);
		if (sink > maxSinkHit)
			maxSinkHit = sink;

		float kHull = st.m_fGrossMassKg * 9.81 * 5.0;
		float cHull = Math.Min(st.m_fGrossMassKg * 4.0, 0.40 * st.m_fGrossMassKg / Math.Max(subDt, 0.002));
		float fn = Math.Clamp(kHull * Math.Min(pen, 0.8) + cHull * sink, 0.0, st.m_fGrossMassKg * 9.81 * 6.0);

		vector vHor = Vector(vWorld[0], 0.0, vWorld[2]);
		float hSpd = vHor.Length();
		vector fFric = vector.Zero;
		if (hSpd > 0.1)
			fFric = -vHor * (0.42 * fn / hSpd);

		vector fWorld = Vector(0.0, fn, 0.0) + fFric;
		fWorldSum = fWorldSum + fWorld;
		mBodySum = mBodySum + F35R_PhysicsState.ForceToMomentBody(offset, st.WorldToBody(fWorld));
	}

	//------------------------------------------------------------------------------------------------
	//! Runs full 3-strut gear, speed-scheduled NWS, differential toe-brakes, hull contact & damage.
	void StepGearAndContact(IEntity owner, COC_F35_FlightComponent bridge, F35R_PhysicsState st, float subDt, bool isAuthority)
	{
		EnsureTrace();
		m_ExcludeOwner = owner;

		bool wasWow = st.m_bWeightOnWheels;
		st.m_bWeightOnWheels = false;
		st.m_bOnBelly = false;
		st.m_fStrutCompNose = 0.0;
		st.m_fStrutCompLeft = 0.0;
		st.m_fStrutCompRight = 0.0;
		st.m_fWheelSlipNose = 0.0;
		st.m_fWheelSlipLeft = 0.0;
		st.m_fWheelSlipRight = 0.0;
		st.m_vGearForceWorld = vector.Zero;
		st.m_vGearForceBody = vector.Zero;
		st.m_vGearMomentBody = vector.Zero;
		st.m_fNoseSteerRad = 0.0;

		vector fWorldSum = vector.Zero;
		vector mBodySum = vector.Zero;

		if (st.m_fGearAnim < 0.25)
		{
			// Speed-scheduled Nose Wheel Steering: 42 deg taxi -> 8 deg @ 35 m/s -> 2.5 deg @ 65 m/s
			float nwsDeg = 42.0;
			if (st.m_fSpeed > 12.0 && st.m_fSpeed <= 35.0)
				nwsDeg = 42.0 - 34.0 * ((st.m_fSpeed - 12.0) / 23.0);
			else if (st.m_fSpeed > 35.0)
				nwsDeg = Math.Max(2.5, 8.0 - 5.5 * Math.Clamp((st.m_fSpeed - 35.0) / 30.0, 0.0, 1.0));
			st.m_fNoseSteerRad = st.m_fInYaw * nwsDeg * Math.DEG2RAD;

			// Anti-skid carbon brakes + differential toe-brake bias at taxi speed
			float brakeL = 0.0;
			float brakeR = 0.0;
			if (st.m_bInBrake)
			{
				brakeL = 1.0;
				brakeR = 1.0;
				if (st.m_fSpeed < 22.0 && Math.AbsFloat(st.m_fInYaw) > 0.60)
				{
					if (st.m_fInYaw < 0.0)
						brakeR = 0.25;
					else
						brakeL = 0.25;
				}
			}

			StepSingleStrut(owner, st, Vector(0.0, 0.0, 5.73), 0.16, 0.42, st.m_fNoseSteerRad, 0.0, subDt, st.m_fStrutCompNose, st.m_fWheelSlipNose, fWorldSum, mBodySum);
			StepSingleStrut(owner, st, Vector(-1.90, 0.0, -0.78), 0.42, 0.48, 0.0, brakeL, subDt, st.m_fStrutCompLeft, st.m_fWheelSlipLeft, fWorldSum, mBodySum);
			StepSingleStrut(owner, st, Vector(1.90, 0.0, -0.78), 0.42, 0.48, 0.0, brakeR, subDt, st.m_fStrutCompRight, st.m_fWheelSlipRight, fWorldSum, mBodySum);
		}

		// Multi-point structural hull contact (belly landings, tailstrikes, wingtip strikes)
		bool anyBelly = false;
		float maxSinkHit = 0.0;
		if (st.m_fAglM < 6.0)
		{
			StepHullContact(owner, bridge, st, Vector(0.0, 1.35, 8.40), subDt, fWorldSum, mBodySum, anyBelly, maxSinkHit);
			StepHullContact(owner, bridge, st, Vector(0.0, 1.55, -5.20), subDt, fWorldSum, mBodySum, anyBelly, maxSinkHit);
			StepHullContact(owner, bridge, st, Vector(-5.35, 2.38, -1.80), subDt, fWorldSum, mBodySum, anyBelly, maxSinkHit);
			StepHullContact(owner, bridge, st, Vector(5.35, 2.38, -1.80), subDt, fWorldSum, mBodySum, anyBelly, maxSinkHit);
			StepHullContact(owner, bridge, st, Vector(0.0, 0.92, 0.40), subDt, fWorldSum, mBodySum, anyBelly, maxSinkHit);
		}

		if (anyBelly)
		{
			st.m_bOnBelly = true;
			st.m_bWeightOnWheels = true;
		}

		st.m_vGearForceWorld = fWorldSum;
		st.m_vGearForceBody = st.WorldToBody(fWorldSum);
		st.m_vGearMomentBody = mBodySum;

		// Touchdown sink rate & air timer
		if (st.m_bWeightOnWheels)
		{
			if (!wasWow)
				st.m_fTouchdownSinkMs = Math.Max(0.0, -st.m_vVelWorld[1]);
			st.m_fAirTimeS = 0.0;
		}
		else
		{
			st.m_fAirTimeS = st.m_fAirTimeS + subDt;
		}

		// Server-authoritative structural damage checks
		if (isAuthority && bridge)
		{
			float decel = st.m_fPrevSpeedMs - st.m_fSpeed;
			if (maxSinkHit > 16.0 || decel > 26.0)
			{
				bridge.F35R_ApplyStructuralDamageServer(1.0, true);
			}
			else if (st.m_bWeightOnWheels && !wasWow && st.m_fTouchdownSinkMs > 7.5)
			{
				float dmg = Math.Clamp((st.m_fTouchdownSinkMs - 7.5) * 0.05, 0.05, 0.45);
				bridge.F35R_ApplyStructuralDamageServer(dmg, false);
			}
			else if (anyBelly && st.m_fSpeed > 8.0)
			{
				bridge.F35R_ApplyStructuralDamageServer(st.m_fSpeed * subDt * 0.0012, false);
			}

			// Gear-extended overspeed damage above 340 KCAS
			float casKts = F35R_Atmosphere.MsToKts(st.m_fCasMs);
			if (!st.m_bWeightOnWheels && st.m_fGearAnim < 0.85 && casKts > 340.0)
			{
				st.m_fGearOverspeedDmgTimer = st.m_fGearOverspeedDmgTimer + subDt;
				if (st.m_fGearOverspeedDmgTimer >= 1.0)
				{
					st.m_fGearOverspeedDmgTimer = 0.0;
					bridge.F35R_ApplyStructuralDamageServer(0.03, false);
				}
			}
			else
			{
				st.m_fGearOverspeedDmgTimer = 0.0;
			}
		}
	}
}
