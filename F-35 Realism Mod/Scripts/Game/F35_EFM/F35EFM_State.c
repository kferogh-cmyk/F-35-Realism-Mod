//! Clean-room F-35B EFM Layer 1: Zero-allocation pre-allocated runtime state structures.
//! All instances are constructed once during component initialization and mutated in-place.

class F35EFM_PilotInput
{
	float m_fPitch;         // -1 (push/nose down) to +1 (pull/nose up)
	float m_fRoll;          // -1 (left wing down) to +1 (right wing down)
	float m_fYaw;           // -1 (nose left) to +1 (nose right)
	float m_fThrottle;      // 0..1 (0..0.82 MIL, 0.82..1.0 AB)
	float m_fBrake;         // 0..1 wheel brakes
	float m_fSpeedbrake;    // 0..1 pilot speedbrake request
	float m_fStovlNozzle;   // 0..1 STOVL hover/nozzle lever (0 = CTOL, 1 = 95 deg hover)
	bool m_bGearDown;
	bool m_bStovlMode;
	bool m_bEngineStart;
	bool m_bParkingBrake;
	bool m_bTrimReset;
	float m_fPitchTrim;     // -1..+1 manual trim

	void Reset()
	{
		m_fPitch = 0.0;
		m_fRoll = 0.0;
		m_fYaw = 0.0;
		m_fThrottle = 0.0;
		m_fBrake = 0.0;
		m_fSpeedbrake = 0.0;
		m_fStovlNozzle = 0.0;
		m_bGearDown = true;
		m_bStovlMode = false;
		m_bEngineStart = true;
		m_bParkingBrake = true;
		m_bTrimReset = false;
		m_fPitchTrim = 0.0;
	}
}

class F35EFM_AirdataState
{
	float m_fAltitudeMSL;
	float m_fAltitudeAGL;
	float m_fTAS;
	float m_fEAS;
	float m_fCAS;
	float m_fMach;
	float m_fQbarPa;
	float m_fQcPa;
	float m_fAlphaRad;
	float m_fBetaRad;
	float m_fAlphaDot;
	float m_fBetaDot;
	float m_fNz;            // Normal load factor (G, +1G in level flight)
	float m_fNy;            // Lateral load factor (G)
	float m_fNx;            // Axial load factor (G)
	float m_fRollRateP;     // Aerospace p (rad/s, right wing down +)
	float m_fPitchRateQ;    // Aerospace q (rad/s, nose up +)
	float m_fYawRateR;      // Aerospace r (rad/s, nose right +)
	float m_fRollRad;       // Bank angle phi (rad)
	float m_fPitchRad;      // Pitch angle theta (rad)
	float m_fHeadingRad;    // Heading psi (rad)
	vector m_vVelWorld;
	vector m_vVelBody;
	vector m_vWindWorld;
	vector m_vWindBody;
	vector m_vRelVelBody;
	vector m_vOmegaBody;    // Enfusion body angular velocity (-q, +r, -p)
	vector m_vGravityBody;

	void Reset()
	{
		m_fAltitudeMSL = 0.0;
		m_fAltitudeAGL = 0.0;
		m_fTAS = 0.0;
		m_fEAS = 0.0;
		m_fCAS = 0.0;
		m_fMach = 0.0;
		m_fQbarPa = 0.0;
		m_fQcPa = 0.0;
		m_fAlphaRad = 0.0;
		m_fBetaRad = 0.0;
		m_fAlphaDot = 0.0;
		m_fBetaDot = 0.0;
		m_fNz = 1.0;
		m_fNy = 0.0;
		m_fNx = 0.0;
		m_fRollRateP = 0.0;
		m_fPitchRateQ = 0.0;
		m_fYawRateR = 0.0;
		m_fRollRad = 0.0;
		m_fPitchRad = 0.0;
		m_fHeadingRad = 0.0;
		m_vVelWorld = vector.Zero;
		m_vVelBody = vector.Zero;
		m_vWindWorld = vector.Zero;
		m_vWindBody = vector.Zero;
		m_vRelVelBody = vector.Zero;
		m_vOmegaBody = vector.Zero;
		m_vGravityBody = Vector(0.0, -F35EFM_Math.GRAVITY, 0.0);
	}
}

class F35EFM_ActuatorState
{
	float m_fTaileronLRad;
	float m_fTaileronRRad;
	float m_fFlaperonLRad;
	float m_fFlaperonRRad;
	float m_fLEFLRad;
	float m_fLEFRRad;
	float m_fRudderLRad;
	float m_fRudderRRad;
	float m_fSpeedbrake01;
	float m_fNozzleDeg;     // 0..95 deg 3BSM vectoring
	float m_fLiftFanDoor01; // 0 = closed, 1 = open
	float m_fLiftFanVaneRad;
	float m_fHydAPressure01;
	float m_fHydBPressure01;

	void Reset()
	{
		m_fTaileronLRad = 0.0;
		m_fTaileronRRad = 0.0;
		m_fFlaperonLRad = 0.0;
		m_fFlaperonRRad = 0.0;
		m_fLEFLRad = 0.0;
		m_fLEFRRad = 0.0;
		m_fRudderLRad = 0.0;
		m_fRudderRRad = 0.0;
		m_fSpeedbrake01 = 0.0;
		m_fNozzleDeg = 0.0;
		m_fLiftFanDoor01 = 0.0;
		m_fLiftFanVaneRad = 0.0;
		m_fHydAPressure01 = 1.0;
		m_fHydBPressure01 = 1.0;
	}
}

class F35EFM_DamageState
{
	float m_fWingLHealth;       // 0..1
	float m_fWingRHealth;       // 0..1
	float m_fTailLHealth;       // 0..1
	float m_fTailRHealth;       // 0..1
	float m_fFinLHealth;        // 0..1
	float m_fFinRHealth;        // 0..1
	float m_fEngineHealth;      // 0..1
	float m_fLiftFanHealth;     // 0..1
	float m_fHydAHealth;        // 0..1
	float m_fHydBHealth;        // 0..1
	float m_fFcsHealth;         // 0..1 (1 = normal CLAW, <0.5 degraded/direct)
	float m_fFuelLeakRateKgS;   // Total leak rate

	void Reset()
	{
		m_fWingLHealth = 1.0;
		m_fWingRHealth = 1.0;
		m_fTailLHealth = 1.0;
		m_fTailRHealth = 1.0;
		m_fFinLHealth = 1.0;
		m_fFinRHealth = 1.0;
		m_fEngineHealth = 1.0;
		m_fLiftFanHealth = 1.0;
		m_fHydAHealth = 1.0;
		m_fHydBHealth = 1.0;
		m_fFcsHealth = 1.0;
		m_fFuelLeakRateKgS = 0.0;
	}
}

class F35EFM_SubstepForces
{
	vector m_vAeroForceBody;
	vector m_vAeroTorqueBody;
	vector m_vPropForceBody;
	vector m_vPropTorqueBody;
	vector m_vGearForceBody;
	vector m_vGearTorqueBody;
	vector m_vCgGravityTorqueBody;
	vector m_vBuffetTorqueBody;
	vector m_vTotalForceBody;
	vector m_vTotalTorqueBody;

	void Clear()
	{
		m_vAeroForceBody = vector.Zero;
		m_vAeroTorqueBody = vector.Zero;
		m_vPropForceBody = vector.Zero;
		m_vPropTorqueBody = vector.Zero;
		m_vGearForceBody = vector.Zero;
		m_vGearTorqueBody = vector.Zero;
		m_vCgGravityTorqueBody = vector.Zero;
		m_vBuffetTorqueBody = vector.Zero;
		m_vTotalForceBody = vector.Zero;
		m_vTotalTorqueBody = vector.Zero;
	}

	void Combine()
	{
		m_vTotalForceBody = m_vAeroForceBody + m_vPropForceBody + m_vGearForceBody;
		m_vTotalTorqueBody = m_vAeroTorqueBody + m_vPropTorqueBody + m_vGearTorqueBody + m_vCgGravityTorqueBody + m_vBuffetTorqueBody;
	}
}

class F35EFM_TelemetryState
{
	float m_fTASMs;
	float m_fCASMs;
	float m_fMach;
	float m_fAltitudeMSLM;
	float m_fAltitudeAGLM;
	float m_fAlphaDeg;
	float m_fBetaDeg;
	float m_fNz;
	float m_fNy;
	float m_fRollDeg;
	float m_fPitchDeg;
	float m_fHeadingDeg;
	float m_fMassKg;
	float m_fFuelKg;
	vector m_vCgLocal;
	float m_fN1Pct;
	float m_fN2Pct;
	float m_fThrustN;
	float m_fLiftFanThrustN;
	float m_fFuelFlowKgS;
	bool m_bAfterburner;
	bool m_bCompressorSurge;
	float m_fNozzleDeg;
	float m_fLiftFanDoor01;
	float m_fStovlBlend01;
	float m_fGearAnim01;
	float m_fGearCompNoseM;
	float m_fGearCompLeftM;
	float m_fGearCompRightM;
	float m_fNoseSteerDeg;
	bool m_bWeightOnWheels;
	float m_fBuffet01;
	vector m_vCameraShake;
	float m_fWingFlex01;
	float m_fVapor01;
	float m_fTaileronLDeg;
	float m_fTaileronRDeg;
	float m_fFlaperonLDeg;
	float m_fFlaperonRDeg;
	float m_fLEFDeg;
	float m_fRudderLDeg;
	float m_fRudderRDeg;
	float m_fSpeedbrake01;
	int m_iClawMode;        // 0 = CTOL Normal, 1 = CTOL Approach, 2 = STOVL UCL, 3 = Degraded Direct
	float m_fHydAPressure01;
	float m_fHydBPressure01;
	float m_fCL;
	float m_fCD;
	float m_fCm;
	// Extended avionics/cockpit telemetry (mutated in-place, zero heap allocation)
	float m_fEgtC;
	float m_fAbBlend01;
	float m_fRollPostLeftN;
	float m_fRollPostRightN;
	float m_fRamDragN;
	float m_fQbarPa;
	float m_fAirTempK;
	float m_fAirPressurePa;
	float m_fAirDensityKgM3;
	float m_fTankFuel0Kg;
	float m_fTankFuel1Kg;
	float m_fTankFuel2Kg;
	float m_fTankFuel3Kg;
	float m_fTankFuel4Kg;
	float m_fVelWorldX;
	float m_fVelWorldY;
	float m_fVelWorldZ;
	float m_fVelBodyX;
	float m_fVelBodyY;
	float m_fVelBodyZ;
	bool m_bNoseWoW;
	bool m_bLeftWoW;
	bool m_bRightWoW;
	bool m_bParkingBrake;
	bool m_bGearDownCmd;
	bool m_bStovlModeCmd;
	bool m_bEngineStartCmd;
	bool m_bEngineRunning;

	void Reset()
	{
		m_fTASMs = 0.0;
		m_fCASMs = 0.0;
		m_fMach = 0.0;
		m_fAltitudeMSLM = 0.0;
		m_fAltitudeAGLM = 0.0;
		m_fAlphaDeg = 0.0;
		m_fBetaDeg = 0.0;
		m_fNz = 1.0;
		m_fNy = 0.0;
		m_fRollDeg = 0.0;
		m_fPitchDeg = 0.0;
		m_fHeadingDeg = 0.0;
		m_fMassKg = 19500.0;
		m_fFuelKg = 4500.0;
		m_vCgLocal = vector.Zero;
		m_fN1Pct = 0.0;
		m_fN2Pct = 0.0;
		m_fThrustN = 0.0;
		m_fLiftFanThrustN = 0.0;
		m_fFuelFlowKgS = 0.0;
		m_bAfterburner = false;
		m_bCompressorSurge = false;
		m_fNozzleDeg = 0.0;
		m_fLiftFanDoor01 = 0.0;
		m_fStovlBlend01 = 0.0;
		m_fGearAnim01 = 1.0;
		m_fGearCompNoseM = 0.0;
		m_fGearCompLeftM = 0.0;
		m_fGearCompRightM = 0.0;
		m_fNoseSteerDeg = 0.0;
		m_bWeightOnWheels = false;
		m_fBuffet01 = 0.0;
		m_vCameraShake = vector.Zero;
		m_fWingFlex01 = 0.0;
		m_fVapor01 = 0.0;
		m_fTaileronLDeg = 0.0;
		m_fTaileronRDeg = 0.0;
		m_fFlaperonLDeg = 0.0;
		m_fFlaperonRDeg = 0.0;
		m_fLEFDeg = 0.0;
		m_fRudderLDeg = 0.0;
		m_fRudderRDeg = 0.0;
		m_fSpeedbrake01 = 0.0;
		m_iClawMode = 0;
		m_fHydAPressure01 = 1.0;
		m_fHydBPressure01 = 1.0;
		m_fCL = 0.0;
		m_fCD = 0.0;
		m_fCm = 0.0;
		m_fEgtC = 20.0;
		m_fAbBlend01 = 0.0;
		m_fRollPostLeftN = 0.0;
		m_fRollPostRightN = 0.0;
		m_fRamDragN = 0.0;
		m_fQbarPa = 0.0;
		m_fAirTempK = 288.15;
		m_fAirPressurePa = 101325.0;
		m_fAirDensityKgM3 = 1.225;
		m_fTankFuel0Kg = 0.0;
		m_fTankFuel1Kg = 0.0;
		m_fTankFuel2Kg = 0.0;
		m_fTankFuel3Kg = 0.0;
		m_fTankFuel4Kg = 0.0;
		m_fVelWorldX = 0.0;
		m_fVelWorldY = 0.0;
		m_fVelWorldZ = 0.0;
		m_fVelBodyX = 0.0;
		m_fVelBodyY = 0.0;
		m_fVelBodyZ = 0.0;
		m_bNoseWoW = false;
		m_bLeftWoW = false;
		m_bRightWoW = false;
		m_bParkingBrake = true;
		m_bGearDownCmd = true;
		m_bStovlModeCmd = false;
		m_bEngineStartCmd = false;
		m_bEngineRunning = false;
	}
}
