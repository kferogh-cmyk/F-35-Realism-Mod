//! Clean-room F-35B EFM Layer 4: Finite-rate hydraulic/EHA actuator suite.
//! Models rate limits, deflection limits, dual Hydraulic A/B pressure,
//! hinge-moment blowback under low pressure, and battle-damage degradation/jamming.

class F35EFM_ActuatorChannel
{
	float m_fPosition;
	float m_fMinPos;
	float m_fMaxPos;
	float m_fMaxRate;
	float m_fHealth;
	bool m_bJammed;
	int m_iHydBus;          // 0 = dual A/B, 1 = A, 2 = B

	void Init(float minPos, float maxPos, float maxRate, int hydBus)
	{
		m_fPosition = 0.0;
		m_fMinPos = minPos;
		m_fMaxPos = maxPos;
		m_fMaxRate = maxRate;
		m_fHealth = 1.0;
		m_bJammed = false;
		m_iHydBus = hydBus;
	}

	float Step(float cmd, float hydAPress, float hydBPress, float qbarPa, float dt)
	{
		if (m_bJammed || m_fHealth <= 0.05)
			return m_fPosition;

		float press = F35EFM_Math.Max(hydAPress, hydBPress);
		if (m_iHydBus == 1)
			press = hydAPress;
		else if (m_iHydBus == 2)
			press = hydBPress;

		float clampedCmd = F35EFM_Math.Clamp(cmd, m_fMinPos, m_fMaxPos);

		// Hinge-moment blowback scales authority down when hydraulic pressure drops at high qbar
		if (press < 0.75)
		{
			float qLoad = F35EFM_Math.Clamp01(qbarPa / 45000.0);
			float blowback = F35EFM_Math.Lerp(1.0, 0.35 + 0.65 * press, qLoad);
			clampedCmd *= blowback;
		}

		float effRate = m_fMaxRate * F35EFM_Math.Clamp(press * m_fHealth, 0.15, 1.0);
		m_fPosition = F35EFM_Math.SlewToward(m_fPosition, clampedCmd, effRate, dt);
		return m_fPosition;
	}
}

class F35EFM_Actuators
{
	protected ref F35EFM_ActuatorChannel m_TailL;
	protected ref F35EFM_ActuatorChannel m_TailR;
	protected ref F35EFM_ActuatorChannel m_FlapL;
	protected ref F35EFM_ActuatorChannel m_FlapR;
	protected ref F35EFM_ActuatorChannel m_LefL;
	protected ref F35EFM_ActuatorChannel m_LefR;
	protected ref F35EFM_ActuatorChannel m_RudL;
	protected ref F35EFM_ActuatorChannel m_RudR;
	protected ref F35EFM_ActuatorChannel m_Speedbrake;
	protected ref F35EFM_ActuatorChannel m_Nozzle;
	protected ref F35EFM_ActuatorChannel m_LiftFanDoor;
	protected ref F35EFM_ActuatorChannel m_LiftFanVane;
	protected bool m_bHydBIsolated;

	void SetHydBIsolated(bool isolated)
	{
		m_bHydBIsolated = isolated;
	}

	void F35EFM_Actuators()
	{
		float d2r = F35EFM_Math.DEG2RAD;
		m_TailL = new F35EFM_ActuatorChannel();
		m_TailR = new F35EFM_ActuatorChannel();
		m_FlapL = new F35EFM_ActuatorChannel();
		m_FlapR = new F35EFM_ActuatorChannel();
		m_LefL = new F35EFM_ActuatorChannel();
		m_LefR = new F35EFM_ActuatorChannel();
		m_RudL = new F35EFM_ActuatorChannel();
		m_RudR = new F35EFM_ActuatorChannel();
		m_Speedbrake = new F35EFM_ActuatorChannel();
		m_Nozzle = new F35EFM_ActuatorChannel();
		m_LiftFanDoor = new F35EFM_ActuatorChannel();
		m_LiftFanVane = new F35EFM_ActuatorChannel();

		m_TailL.Init(-28.0 * d2r, 24.0 * d2r, 85.0 * d2r, 0);
		m_TailR.Init(-28.0 * d2r, 24.0 * d2r, 85.0 * d2r, 0);
		m_FlapL.Init(-25.0 * d2r, 32.0 * d2r, 95.0 * d2r, 0);
		m_FlapR.Init(-25.0 * d2r, 32.0 * d2r, 95.0 * d2r, 0);
		m_LefL.Init(-2.0 * d2r, 34.0 * d2r, 42.0 * d2r, 1);
		m_LefR.Init(-2.0 * d2r, 34.0 * d2r, 42.0 * d2r, 2);
		m_RudL.Init(-30.0 * d2r, 30.0 * d2r, 90.0 * d2r, 1);
		m_RudR.Init(-30.0 * d2r, 30.0 * d2r, 90.0 * d2r, 2);
		m_Speedbrake.Init(0.0, 1.0, 0.85, 2);
		m_Nozzle.Init(0.0, 95.0, 38.0, 0); // 0 -> 95 deg in 2.5 s (published 3BSM slew)
		m_LiftFanDoor.Init(0.0, 1.0, 0.45, 0);
		m_LiftFanVane.Init(-15.0 * d2r, 22.0 * d2r, 55.0 * d2r, 0);
	}

	void Reset(float nozzleDeg, float liftFanDoor01)
	{
		m_TailL.m_fPosition = 0.0;
		m_TailR.m_fPosition = 0.0;
		m_FlapL.m_fPosition = 0.0;
		m_FlapR.m_fPosition = 0.0;
		m_LefL.m_fPosition = 0.0;
		m_LefR.m_fPosition = 0.0;
		m_RudL.m_fPosition = 0.0;
		m_RudR.m_fPosition = 0.0;
		m_Speedbrake.m_fPosition = 0.0;
		m_Nozzle.m_fPosition = F35EFM_Math.Clamp(nozzleDeg, 0.0, 95.0);
		m_LiftFanDoor.m_fPosition = F35EFM_Math.Clamp01(liftFanDoor01);
		m_LiftFanVane.m_fPosition = 0.0;
	}

	void Step(
		float tailLCmdRad,
		float tailRCmdRad,
		float flapLCmdRad,
		float flapRCmdRad,
		float lefCmdRad,
		float rudLCmdRad,
		float rudRCmdRad,
		float speedbrakeCmd01,
		float nozzleCmdDeg,
		float liftFanDoorCmd01,
		float liftFanVaneCmdRad,
		float engineN2Pct,
		float qbarPa,
		F35EFM_DamageState dmg,
		float dt,
		F35EFM_ActuatorState outState
	)
	{
		// Dual hydraulic pressure driven by engine N2, bus health, and cockpit HYD B ISOL switch
		float pumpFactor = F35EFM_Math.Clamp01((engineN2Pct - 20.0) / 42.0);
		float targetA = F35EFM_Math.Max(pumpFactor * dmg.m_fHydAHealth, 0.25 * dmg.m_fHydAHealth);
		float targetB = 0.0;
		if (!m_bHydBIsolated)
			targetB = F35EFM_Math.Max(pumpFactor * dmg.m_fHydBHealth, 0.25 * dmg.m_fHydBHealth);
		outState.m_fHydAPressure01 = F35EFM_Math.Lerp(outState.m_fHydAPressure01, targetA, F35EFM_Math.Clamp01(dt * 3.0));
		outState.m_fHydBPressure01 = F35EFM_Math.Lerp(outState.m_fHydBPressure01, targetB, F35EFM_Math.Clamp01(dt * 3.0));

		float pA = outState.m_fHydAPressure01;
		float pB = outState.m_fHydBPressure01;

		m_TailL.m_fHealth = dmg.m_fTailLHealth;
		m_TailR.m_fHealth = dmg.m_fTailRHealth;
		m_FlapL.m_fHealth = dmg.m_fWingLHealth;
		m_FlapR.m_fHealth = dmg.m_fWingRHealth;
		m_LefL.m_fHealth = dmg.m_fWingLHealth;
		m_LefR.m_fHealth = dmg.m_fWingRHealth;
		m_RudL.m_fHealth = dmg.m_fFinLHealth;
		m_RudR.m_fHealth = dmg.m_fFinRHealth;
		m_LiftFanDoor.m_fHealth = dmg.m_fLiftFanHealth;
		m_LiftFanVane.m_fHealth = dmg.m_fLiftFanHealth;

		outState.m_fTaileronLRad = m_TailL.Step(tailLCmdRad, pA, pB, qbarPa, dt);
		outState.m_fTaileronRRad = m_TailR.Step(tailRCmdRad, pA, pB, qbarPa, dt);
		outState.m_fFlaperonLRad = m_FlapL.Step(flapLCmdRad, pA, pB, qbarPa, dt);
		outState.m_fFlaperonRRad = m_FlapR.Step(flapRCmdRad, pA, pB, qbarPa, dt);
		outState.m_fLEFLRad = m_LefL.Step(lefCmdRad, pA, pB, qbarPa, dt);
		outState.m_fLEFRRad = m_LefR.Step(lefCmdRad, pA, pB, qbarPa, dt);
		outState.m_fRudderLRad = m_RudL.Step(rudLCmdRad, pA, pB, qbarPa, dt);
		outState.m_fRudderRRad = m_RudR.Step(rudRCmdRad, pA, pB, qbarPa, dt);
		outState.m_fSpeedbrake01 = m_Speedbrake.Step(speedbrakeCmd01, pA, pB, qbarPa, dt);
		outState.m_fNozzleDeg = m_Nozzle.Step(nozzleCmdDeg, pA, pB, qbarPa, dt);
		outState.m_fLiftFanDoor01 = m_LiftFanDoor.Step(liftFanDoorCmd01, pA, pB, qbarPa, dt);
		outState.m_fLiftFanVaneRad = m_LiftFanVane.Step(liftFanVaneCmdRad, pA, pB, qbarPa, dt);
	}
}
