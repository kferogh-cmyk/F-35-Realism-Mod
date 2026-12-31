//------------------------------------------------------------------------------------------------
[ComponentEditorProps(category: "F35R/Flight", description: "DCS-level F-35B Lightning II 6-DOF aerodynamics, F135-PW-600 propulsion, ISA atmosphere, dynamic mass, and weight-limited Rolls-Royce LiftSystem STOVL.")]
class F35R_FlightModelComponentClass : ScriptComponentClass
{
}

//------------------------------------------------------------------------------------------------
//! Research-backed, calculation-driven F-35B Lightning II flight physics component.
//!
//! Public reference baseline:
//!  - Operating Empty Weight (w/ pilot): 14,729 kg (32,472 lb)
//!  - Internal fuel capacity: 6,123 kg (13,500 lb)
//!  - Wing area / span / MAC: 42.7 m^2 (460 ft^2) / 10.7 m (35 ft) / 4.6 m (AR = 2.681)
//!  - Pratt & Whitney F135-PW-600: 120.1 kN (27,000 lbf) dry, 182.4 kN (41,000 lbf) AB
//!  - Rolls-Royce LiftSystem total vertical lift (ISA SL): 180.15 kN (40,500 lbf)
//!  - Design vertical landing weight limit: 17,622 kg (38,850 lb)
//!  - Placard limits: Mach 1.60 / 700 KCAS, +7.0 g / -3.0 g, 50 deg trimmed AoA, 250 KCAS STOVL
//!
//! All calculations are pure/deterministic (no static tables, no extra RPCs) so server and pilot
//! prediction always agree.
//------------------------------------------------------------------------------------------------
class F35R_FlightModelComponent : ScriptComponent
{
	static const float GRAVITY = 9.81;

	//------------------------------------------------------------------------------------------------
	// Mass & Geometry
	//------------------------------------------------------------------------------------------------
	[Attribute("14729", UIWidgets.EditBox, "Operating empty mass incl. pilot, kg (F-35B: ~32,472 lb).", category: "F35R Mass & Geometry")]
	protected float m_fEmptyMassKg;

	[Attribute("6123", UIWidgets.EditBox, "Internal fuel capacity, kg (F-35B: ~13,500 lb).", category: "F35R Mass & Geometry")]
	protected float m_fMaxFuelKg;

	[Attribute("42.7", UIWidgets.EditBox, "Wing reference area, m^2 (460 ft^2).", category: "F35R Mass & Geometry")]
	protected float m_fWingArea;

	[Attribute("10.7", UIWidgets.EditBox, "Wing span, m (35 ft; AR = 2.681).", category: "F35R Mass & Geometry")]
	protected float m_fWingSpan;

	[Attribute("4.6", UIWidgets.EditBox, "Mean aerodynamic chord, m.", category: "F35R Mass & Geometry")]
	protected float m_fMeanChord;

	[Attribute("0.76", UIWidgets.Slider, "Oswald span efficiency factor e (k0 = 1 / (pi * AR * e)).", "0.5 0.95 0.01", category: "F35R Mass & Geometry")]
	protected float m_fOswaldE;

	//------------------------------------------------------------------------------------------------
	// Aerodynamics (Polhamus vortex lift + Sears-Haack wave drag)
	//------------------------------------------------------------------------------------------------
	[Attribute("0.0195", UIWidgets.Slider, "Clean stealth subsonic zero-lift drag coefficient CD0.", "0.01 0.06 0.0005", category: "F35R Aero")]
	protected float m_fCD0Clean;

	[Attribute("0.029", UIWidgets.Slider, "Transonic Sears-Haack peak wave drag at M=1.08.", "0.005 0.08 0.001", category: "F35R Aero")]
	protected float m_fWaveDragPeak;

	[Attribute("0.021", UIWidgets.Slider, "Supersonic wave drag increment at M>=1.60.", "0.005 0.06 0.001", category: "F35R Aero")]
	protected float m_fWaveDragSupersonic;

	[Attribute("3.15", UIWidgets.Slider, "Subsonic lift-curve slope CL_alpha, /rad (AR=2.681 clipped delta).", "2 5 0.05", category: "F35R Aero")]
	protected float m_fCLAlphaSubsonic;

	[Attribute("1.15", UIWidgets.Slider, "Polhamus LEX leading-edge vortex lift coefficient Kv.", "0 3 0.05", category: "F35R Aero")]
	protected float m_fVortexKv;

	[Attribute("0.08", UIWidgets.Slider, "Zero-AoA camber + LEX lift coefficient CL0.", "0 0.25 0.005", category: "F35R Aero")]
	protected float m_fCL0;

	[Attribute("0.28", UIWidgets.Slider, "Extra max lift with gear down (LEF/flaperon landing schedule).", "0 0.8 0.01", category: "F35R Aero")]
	protected float m_fGearCLBonus;

	[Attribute("0.14", UIWidgets.Slider, "Wieselsberger ground-effect lift gain at 0 m AGL (fades over one wingspan).", "0 0.4 0.01", category: "F35R Aero")]
	protected float m_fGroundEffectLiftGain;

	[Attribute("0.25", UIWidgets.Slider, "Ground-effect induced-drag reduction at 0 m AGL.", "0 0.5 0.01", category: "F35R Aero")]
	protected float m_fGroundEffectInducedReduction;

	[Attribute("0.028", UIWidgets.Slider, "Gear-extended zero-lift drag increment CD0.", "0 0.1 0.001", category: "F35R Aero")]
	protected float m_fGearDragCD0;

	[Attribute("0.038", UIWidgets.Slider, "STOVL doors/nozzle/fan drag increment CD0 at full conversion.", "0 0.12 0.001", category: "F35R Aero")]
	protected float m_fStovlDragCD0;

	//------------------------------------------------------------------------------------------------
	// Pratt & Whitney F135-PW-600 Propulsion & TSFC
	//------------------------------------------------------------------------------------------------
	[Attribute("120100", UIWidgets.EditBox, "Military (dry) thrust at ISA SL, N (27,000 lbf).", category: "F35R Propulsion")]
	protected float m_fThrustMilSL;

	[Attribute("182377", UIWidgets.EditBox, "Max afterburner thrust at ISA SL, N (41,000 lbf).", category: "F35R Propulsion")]
	protected float m_fThrustAbSL;

	[Attribute("0.0000215", UIWidgets.EditBox, "Dry thrust-specific fuel consumption, kg/(N*s) (~0.76 lb/lbf*hr).", category: "F35R Propulsion")]
	protected float m_fTsfcDry;

	[Attribute("0.0000520", UIWidgets.EditBox, "Afterburner thrust-specific fuel consumption, kg/(N*s) (~1.84 lb/lbf*hr).", category: "F35R Propulsion")]
	protected float m_fTsfcAb;

	//------------------------------------------------------------------------------------------------
	// Dedicated F135 spool & afterburner light-off tuning
	//------------------------------------------------------------------------------------------------
	[Attribute("0.26", UIWidgets.Slider, "Spool accel below 65% rpm, fraction/s.", "0.05 1.0 0.01", category: "F35R Propulsion Spool")]
	protected float m_fSpoolAccelLow;

	[Attribute("0.68", UIWidgets.Slider, "Spool accel 65%..100% rpm, fraction/s.", "0.1 2.0 0.01", category: "F35R Propulsion Spool")]
	protected float m_fSpoolAccelMid;

	[Attribute("0.45", UIWidgets.Slider, "Spool accel through afterburner stages, fraction/s.", "0.1 2.0 0.01", category: "F35R Propulsion Spool")]
	protected float m_fSpoolAccelAb;

	[Attribute("0.45", UIWidgets.Slider, "Spool decel below AB, fraction/s.", "0.1 2.0 0.01", category: "F35R Propulsion Spool")]
	protected float m_fSpoolDecelDry;

	[Attribute("0.85", UIWidgets.Slider, "Spool decel from AB, fraction/s.", "0.1 2.0 0.01", category: "F35R Propulsion Spool")]
	protected float m_fSpoolDecelAb;

	[Attribute("0.22", UIWidgets.Slider, "Afterburner light-off delay before AB thrust rises, s.", "0 1.0 0.01", category: "F35R Propulsion Spool")]
	protected float m_fAbLightDelayS;

	[Attribute("0.18", UIWidgets.Slider, "Engine shutdown RPM run-down rate, fraction/s.", "0.05 1.0 0.01", category: "F35R Propulsion Spool")]
	protected float m_fSpoolRunDown;

	[Attribute("0.28", UIWidgets.Slider, "Ground/flight idle fuel flow floor, kg/s (~2,200 lb/hr).", "0.05 1 0.01", category: "F35R Propulsion")]
	protected float m_fIdleFuelFlowKgS;

	[Attribute("1.60", UIWidgets.Slider, "FADEC placard max Mach number.", "1.0 2.2 0.01", category: "F35R Propulsion")]
	protected float m_fPlacardMach;

	[Attribute("700.0", UIWidgets.EditBox, "FADEC placard max calibrated airspeed, KCAS.", category: "F35R Propulsion")]
	protected float m_fPlacardCasKts;

	//------------------------------------------------------------------------------------------------
	// Rolls-Royce LiftSystem STOVL
	//------------------------------------------------------------------------------------------------
	[Attribute("180150", UIWidgets.EditBox, "Total STOVL vertical thrust at ISA SL, N (40,500 lbf).", category: "F35R STOVL")]
	protected float m_fThrustHoverSL;

	[Attribute("17622", UIWidgets.EditBox, "Design max vertical landing gross mass, kg (38,850 lb).", category: "F35R STOVL")]
	protected float m_fMaxVerticalLandingKg;

	[Attribute("3.85", UIWidgets.Slider, "STOVL hover fuel flow at full lift demand, kg/s.", "1 8 0.05", category: "F35R STOVL")]
	protected float m_fHoverFuelFlowKgS;

	[Attribute("250.0", UIWidgets.Slider, "Max calibrated airspeed for STOVL conversion, KCAS.", "150 320 5", category: "F35R STOVL")]
	protected float m_fStovlMaxCasKts;

	//------------------------------------------------------------------------------------------------
	// Dedicated STOVL / semi-jetborne vectoring & hover dynamics tuning
	//------------------------------------------------------------------------------------------------
	[Attribute("95.0", UIWidgets.Slider, "Main nozzle max vector angle in STOVL, deg (F-35B: 95).", "60 110 1", category: "F35R STOVL Dynamics")]
	protected float m_fNozzleMaxAngleDeg;

	[Attribute("0.65", UIWidgets.Slider, "STOVL blend fraction at which the main nozzle reaches max angle.", "0.3 0.95 0.01", category: "F35R STOVL Dynamics")]
	protected float m_fNozzleFullBlend;

	[Attribute("0.05", UIWidgets.Slider, "STOVL blend where the lift fan begins to engage.", "0 0.4 0.01", category: "F35R STOVL Dynamics")]
	protected float m_fLiftFanEngageStart;

	[Attribute("0.75", UIWidgets.Slider, "STOVL blend where the lift fan reaches full authority.", "0.4 1.0 0.01", category: "F35R STOVL Dynamics")]
	protected float m_fLiftFanEngageEnd;

	[Attribute("0.60", UIWidgets.Slider, "Hover velocity-command response time constant, s (hover inertia).", "0.2 2.0 0.05", category: "F35R STOVL Dynamics")]
	protected float m_fHoverResponseTau;

	[Attribute("5.0", UIWidgets.Slider, "Hover commanded vertical acceleration limit (up), m/s^2.", "1 12 0.1", category: "F35R STOVL Dynamics")]
	protected float m_fHoverVertAccelUp;

	[Attribute("2.5", UIWidgets.Slider, "Hover commanded vertical acceleration limit (sink), m/s^2.", "0.5 8 0.1", category: "F35R STOVL Dynamics")]
	protected float m_fHoverVertAccelDown;

	[Attribute("0.60", UIWidgets.Slider, "Max hover lateral acceleration as fraction of hover thrust-to-mass.", "0.2 0.9 0.01", category: "F35R STOVL Dynamics")]
	protected float m_fHoverLateralFrac;

	[Attribute("0.012", UIWidgets.Slider, "Hover attitude lean per m/s^2 of commanded horizontal acceleration.", "0 0.05 0.001", category: "F35R STOVL Dynamics")]
	protected float m_fHoverLeanGain;

	[Attribute("2.5", UIWidgets.Slider, "Hover attitude alignment rate gain, 1/s.", "0.5 6 0.1", category: "F35R STOVL Dynamics")]
	protected float m_fHoverAttitudeGain;

	[Attribute("0.80", UIWidgets.Slider, "Hover altitude-hold stiffness, 1/s.", "0.1 2 0.05", category: "F35R STOVL Dynamics")]
	protected float m_fHoverHoldGain;

	[Attribute("2.0", UIWidgets.Slider, "Hover altitude-hold max climb/sink command, m/s.", "0.5 6 0.1", category: "F35R STOVL Dynamics")]
	protected float m_fHoverHoldMaxClimb;

	[Attribute("0", UIWidgets.CheckBox, "Assist: force MIL throttle when converting from STOVL to CTOL in flight (DCS default: pilot works the throttle).", category: "F35R STOVL Dynamics")]
	protected bool m_bAssistAutoMilStovlExit;

	[Attribute("0.48", UIWidgets.Slider, "Lift-fan mass-flow share of total hover thrust (for inlet ram drag).", "0.2 0.8 0.01", category: "F35R STOVL Dynamics")]
	protected float m_fLiftFanMassFlowFrac;

	[Attribute("260.0", UIWidgets.Slider, "Lift-fan exit velocity, m/s (for inlet ram drag).", "150 400 5", category: "F35R STOVL Dynamics")]
	protected float m_fLiftFanExitVelocityMs;

	[Attribute("0.075", UIWidgets.Slider, "Jet-induced suckdown peak thrust loss near the ground.", "0 0.2 0.005", category: "F35R STOVL Dynamics")]
	protected float m_fHoverSuckdownPeak;

	[Attribute("0.035", UIWidgets.Slider, "Fuselage fountain lift gain below 5 m AGL when wings level.", "0 0.1 0.005", category: "F35R STOVL Dynamics")]
	protected float m_fHoverFountainGain;

	[Attribute("0.04", UIWidgets.Slider, "Base Hot Gas Ingestion thrust loss below 3.5 m AGL.", "0 0.12 0.005", category: "F35R STOVL Dynamics")]
	protected float m_fHoverHgiBase;

	[Attribute("0.055", UIWidgets.Slider, "Tailwind HGI penalty peak below 14 m AGL.", "0 0.15 0.005", category: "F35R STOVL Dynamics")]
	protected float m_fHoverHgiTailwind;

	[Attribute("0.035", UIWidgets.Slider, "Crosswind HGI penalty peak below 14 m AGL.", "0 0.12 0.005", category: "F35R STOVL Dynamics")]
	protected float m_fHoverHgiCrosswind;

	//------------------------------------------------------------------------------------------------
	// CLAW / Structural Envelope
	//------------------------------------------------------------------------------------------------
	[Attribute("7.0", UIWidgets.Slider, "Positive G limit at clean/light gross mass (<=21,500 kg).", "4 9 0.1", category: "F35R CLAW")]
	protected float m_fPosGLimitClean;

	[Attribute("5.5", UIWidgets.Slider, "Positive G limit at heavy gross mass (>=25,500 kg).", "3 8 0.1", category: "F35R CLAW")]
	protected float m_fPosGLimitHeavy;

	[Attribute("-3.0", UIWidgets.Slider, "Negative G limit.", "-4 -1 0.1", category: "F35R CLAW")]
	protected float m_fNegGLimit;

	[Attribute("50.0", UIWidgets.Slider, "Max trimmed angle of attack, deg.", "24 60 1", category: "F35R CLAW")]
	protected float m_fMaxAoADeg;

	[Attribute("218.0", UIWidgets.Slider, "Peak roll rate at optimal dynamic pressure, deg/s.", "120 300 1", category: "F35R CLAW")]
	protected float m_fMaxRollRateDegS;

	[Attribute("18.0", UIWidgets.Slider, "AoA where roll-rate authority starts falling off, deg.", "8 30 1", category: "F35R CLAW")]
	protected float m_fRollFalloffAoADeg;

	[Attribute("48.0", UIWidgets.Slider, "AoA span over which roll rate falls to minimum authority, deg.", "10 80 1", category: "F35R CLAW")]
	protected float m_fRollFalloffSpanDeg;

	//------------------------------------------------------------------------------------------------
	// Debug / developer overlay
	//------------------------------------------------------------------------------------------------
	[Attribute("0", UIWidgets.CheckBox, "Show bottom debug telemetry strip and control deck by default (dev toggle action F35_ToggleDebugTelemetry overrides at runtime).", category: "F35R Debug")]
	protected bool m_bDebugOverlayByDefault;

	//------------------------------------------------------------------------------------------------
	// Environment / Non-Standard Atmosphere
	//------------------------------------------------------------------------------------------------
	[Attribute("1", UIWidgets.CheckBox, "Use live world temperature & diurnal weather curve (GTG_ThermalClimate + TimeAndWeatherManagerEntity).", category: "F35R Environment")]
	protected bool m_bUseWorldEnvironment;

	[Attribute("15.0", UIWidgets.Slider, "Manual sea-level ambient temperature override, deg C (used when UseWorldEnvironment is disabled).", "-40 60 0.5", category: "F35R Environment")]
	protected float m_fOverrideSlTempC;

	[Attribute("1013.25", UIWidgets.Slider, "Manual sea-level pressure (QNH) override, hPa (used when UseWorldEnvironment is disabled).", "950 1050 0.25", category: "F35R Environment")]
	protected float m_fOverrideSlPressureHpa;

	//------------------------------------------------------------------------------------------------
	// Non-FFB HOTAS Tuning
	//------------------------------------------------------------------------------------------------
	[Attribute("1", UIWidgets.CheckBox, "Bypass software stick spring when a physical joystick/HOTAS is active.", category: "F35R Non-FFB HOTAS")]
	protected bool m_bDirectHotasStick;

	[Attribute("0.02", UIWidgets.Slider, "Smooth rescaled center deadzone for physical HOTAS axes.", "0 0.1 0.005", category: "F35R Non-FFB HOTAS")]
	protected float m_fHotasDeadzone;

	[Attribute("0.25", UIWidgets.Slider, "DCS-style pitch S-curve for fine center precision.", "0 0.6 0.01", category: "F35R Non-FFB HOTAS")]
	protected float m_fHotasPitchCurve;

	[Attribute("0.25", UIWidgets.Slider, "DCS-style roll S-curve for fine center precision.", "0 0.6 0.01", category: "F35R Non-FFB HOTAS")]
	protected float m_fHotasRollCurve;

	[Attribute("0.30", UIWidgets.Slider, "DCS-style yaw/rudder S-curve for nosewheel and rudder precision.", "0 0.6 0.01", category: "F35R Non-FFB HOTAS")]
	protected float m_fHotasYawCurve;

	[Attribute("0.82", UIWidgets.Slider, "Start of virtual MIL detent shelf on physical throttle (0..1).", "0.70 0.92 0.01", category: "F35R Non-FFB HOTAS")]
	protected float m_fHotasAbDetentLow;

	[Attribute("0.90", UIWidgets.Slider, "End of virtual MIL detent shelf on physical throttle (0..1); above lights AB.", "0.78 0.96 0.01", category: "F35R Non-FFB HOTAS")]
	protected float m_fHotasAbDetentHigh;

	//------------------------------------------------------------------------------------------------
	// Cached runtime telemetry (for PCD / HMDS / FWS consumers)
	//------------------------------------------------------------------------------------------------
	protected float m_fTelGrossMassKg = 14729;
	protected float m_fTelStoresMassKg;
	protected float m_fTelExtCD0;
	protected float m_fTelMach;
	protected float m_fTelCasKts;
	protected float m_fTelTasKts;
	protected float m_fTelAirDensity = 1.225;
	protected float m_fTelDynamicPressure;
	protected float m_fTelThrustN;
	protected float m_fTelFuelFlowKgS;
	protected float m_fTelMaxHoverThrustN = 180150;
	protected float m_fTelActiveGLimit = 7.0;
	protected float m_fTelOatC = 15.0;
	protected float m_fTelSlTempC = 15.0;
	protected float m_fTelStaticPressHpa = 1013.25;
	protected float m_fTelQnhHpa = 1013.25;
	protected float m_fTelPressAltFt;
	protected float m_fTelDensAltFt;
	protected int m_iTelClawMode;
	protected bool m_bTelGLimiting;
	protected bool m_bTelAoALimiting;
	protected float m_fTelOnSpeedAoADeg = 11.5;
	protected float m_fTelWindKts;
	protected float m_fTelWindDirDeg;
	protected float m_fTelSpecificExcessPower;
	protected float m_fTelStovlGeIntensity;
	protected float m_fTelNozzleAngleDeg;
	protected float m_fTelLiftFanAuthority;
	protected float m_fTelCgMacPct = 23.9;
	protected float m_fTelLiftFanThrustN;
	protected float m_fTel3BsmThrustN;
	protected float m_fTelRollPostLN;
	protected float m_fTelRollPostRN;

	// Clean-sheet 6-DOF physics engine instance (lazily allocated once per aircraft)
	protected ref F35R_FlightPhysicsEngine m_Engine;

	//------------------------------------------------------------------------------------------------
	//! Returns (and lazily creates) the clean-sheet 6-DOF physics engine for this aircraft.
	F35R_FlightPhysicsEngine GetPhysicsEngine()
	{
		if (!m_Engine)
			m_Engine = new F35R_FlightPhysicsEngine();

		return m_Engine;
	}

	//------------------------------------------------------------------------------------------------
	F35R_PhysicsState GetPhysicsState()
	{
		if (!m_Engine)
			return null;

		return m_Engine.GetState();
	}

	//------------------------------------------------------------------------------------------------
	//! Executes one clean-sheet 6-DOF physics frame.
	void StepPhysics(COC_F35_FlightComponent bridge, IEntity owner, Physics physics, int packed, float dt)
	{
		GetPhysicsEngine().Step(bridge, owner, physics, packed, dt, this);
	}

	//------------------------------------------------------------------------------------------------
	//! Resolves current sea-level ambient temperature (deg C) and pressure (Pa) deterministically.
	void ResolveEnvironment(BaseWorld world, out float slTempC, out float slPressPa)
	{
		if (m_bUseWorldEnvironment)
		{
			slTempC = F35R_Atmosphere.GetAmbientSeaLevelTempC(world);
			slPressPa = F35R_Atmosphere.GetAmbientSeaLevelPressurePa(slTempC);
		}
		else
		{
			slTempC = m_fOverrideSlTempC;
			slPressPa = m_fOverrideSlPressureHpa * 100.0;
		}
	}

	//------------------------------------------------------------------------------------------------
	// Pure deterministic helpers
	//------------------------------------------------------------------------------------------------
	protected static float SmoothStep01(float a, float b, float x)
	{
		float d = b - a;
		if (Math.AbsFloat(d) < 0.00001)
			return 0.0;

		float t = Math.Clamp((x - a) / d, 0.0, 1.0);
		return t * t * (3.0 - 2.0 * t);
	}

	//------------------------------------------------------------------------------------------------
	float ComputeGrossMassKg(float fuelKg, float storesMassKg)
	{
		float f = Math.Max(fuelKg, 0.0);
		float st = Math.Max(storesMassKg, 0.0);
		return Math.Max(m_fEmptyMassKg, m_fEmptyMassKg + f + st);
	}

	//------------------------------------------------------------------------------------------------
	float ComputeActiveGLimit(float grossMassKg)
	{
		float t = Math.Clamp((grossMassKg - 21500.0) / 4000.0, 0.0, 1.0);
		return m_fPosGLimitClean + (m_fPosGLimitHeavy - m_fPosGLimitClean) * t;
	}

	//------------------------------------------------------------------------------------------------
	float ComputeWaveDrag(float mach)
	{
		if (mach <= 0.88)
			return 0.0;

		if (mach <= 1.08)
			return m_fWaveDragPeak * SmoothStep01(0.88, 1.08, mach);

		return m_fWaveDragPeak + (m_fWaveDragSupersonic - m_fWaveDragPeak) * SmoothStep01(1.08, 1.60, mach);
	}

	//------------------------------------------------------------------------------------------------
	float ComputeLiftSlope(float mach)
	{
		if (mach < 0.85)
			return m_fCLAlphaSubsonic / Math.Sqrt(Math.Max(1.0 - mach * mach, 0.25));

		if (mach <= 1.02)
		{
			float p = m_fCLAlphaSubsonic / Math.Sqrt(1.0 - 0.85 * 0.85);
			return p + (m_fCLAlphaSubsonic * 1.48 - p) * SmoothStep01(0.85, 1.02, mach);
		}

		float ackeret = 4.0 / Math.Sqrt(Math.Max(mach * mach - 1.0, 0.04));
		return Math.Clamp(ackeret, 2.0, m_fCLAlphaSubsonic * 1.48);
	}

	//------------------------------------------------------------------------------------------------
	// Pure deterministic Non-FFB HOTAS shaping helpers
	//------------------------------------------------------------------------------------------------
	float ApplySmoothDeadzone(float v, float dz)
	{
		float d = Math.Clamp(dz, 0.0, 0.25);
		float av = Math.AbsFloat(v);
		if (av <= d)
			return 0.0;

		float outVal = (av - d) / Math.Max(1.0 - d, 0.01);
		if (v < 0.0)
			return Math.Clamp(-outVal, -1.0, 1.0);

		return Math.Clamp(outVal, -1.0, 1.0);
	}

	//------------------------------------------------------------------------------------------------
	float ApplyHotasCurve(float v, float curve)
	{
		float u = Math.Clamp(v, -1.0, 1.0);
		float c = Math.Clamp(curve, 0.0, 0.75);
		return u * ((1.0 - c) + c * u * u);
	}

	//------------------------------------------------------------------------------------------------
	//! Maps physical throttle lever (0..1) with a flat virtual MIL detent shelf so non-FFB throttles
	//! cleanly hold 100% dry MIL without accidentally lighting afterburner.
	float MapPhysicalThrottleWithDetent(float lever01)
	{
		float l = Math.Clamp(lever01, 0.0, 1.0);
		float lo = Math.Clamp(m_fHotasAbDetentLow, 0.65, 0.94);
		float hi = Math.Clamp(m_fHotasAbDetentHigh, lo + 0.02, 0.98);
		if (l < 0.025)
			return 0.0;

		if (l <= lo)
			return (l - 0.025) / Math.Max(lo - 0.025, 0.01);

		if (l <= hi)
			return 1.0;

		return 1.0 + 0.10 * Math.Clamp((l - hi) / Math.Max(1.0 - hi, 0.01), 0.0, 1.0);
	}

	//------------------------------------------------------------------------------------------------
	//! Returns throttle detent stage: 0 = IDLE, 1 = DRY, 2 = MIL, 3..7 = AB 1..5.
	int ClassifyThrottleStage(float throttleLever, bool hasPhysicalLever, float lever01)
	{
		if (throttleLever <= 0.03)
			return 0;

		float lo = Math.Clamp(m_fHotasAbDetentLow, 0.65, 0.94);
		float hi = Math.Clamp(m_fHotasAbDetentHigh, lo + 0.02, 0.98);
		if (throttleLever < 0.995)
		{
			if (hasPhysicalLever && lever01 >= lo && lever01 <= hi)
				return 2;

			return 1;
		}

		if (throttleLever <= 1.005)
			return 2;

		int stage = 3 + Math.Floor(((throttleLever - 1.005) / 0.095) * 5.0);
		return Math.ClampInt(stage, 3, 7);
	}

	//------------------------------------------------------------------------------------------------
	//! Dynamic mass & outboard-store moment-of-inertia multipliers relative to 18,000 kg clean jet.
	void ComputeInertiaScales(float grossMassKg, float storesMassKg, float extCD0, out float scaleRoll, out float scalePitch, out float scaleYaw)
	{
		float massRatio = Math.Clamp(grossMassKg / 18000.0, 0.82, 1.55);
		float wingStoreFactor = Math.Clamp(extCD0 / 0.024, 0.0, 1.0);
		scaleRoll = Math.Clamp(0.84 + 0.28 * (massRatio - 0.82) + 0.36 * wingStoreFactor, 0.84, 1.52);
		scalePitch = Math.Clamp(0.84 + 0.72 * (massRatio - 0.82), 0.84, 1.38);
		scaleYaw = Math.Clamp(0.86 + 0.42 * (massRatio - 0.82) + 0.26 * wingStoreFactor, 0.86, 1.42);
	}

	//------------------------------------------------------------------------------------------------
	//! Realistic directional side-force coefficient CY_beta (opposes sideslip beta).
	float ComputeSideForceCoeff(float betaRad, float aoaRad, float mach)
	{
		float cyBeta = -0.82 * (1.0 + 0.22 * SmoothStep01(0.85, 1.15, mach));
		cyBeta = cyBeta * (1.0 - 0.55 * SmoothStep01(28.0 * Math.DEG2RAD, 52.0 * Math.DEG2RAD, Math.AbsFloat(aoaRad)));
		return cyBeta * betaRad;
	}

	//------------------------------------------------------------------------------------------------
	//! Transonic aerodynamic-center aft shift pitching moment (Mach tuck), compensated by CLAW trim.
	float ComputeTransonicCmShift(float mach)
	{
		return -0.055 * SmoothStep01(0.88, 1.25, mach) + 0.015 * SmoothStep01(1.25, 1.60, mach);
	}

	//------------------------------------------------------------------------------------------------
	//! Dynamic F-35B peak roll rate (rad/s): ~218 deg/s clean at optimal qBar, reduced by high AoA,
	//! transonic compressibility, low qBar, and heavy outboard wing stores.
	float ComputeMaxRollRateRad(float qBar, float aoaRad, float mach, float scaleRoll)
	{
		float qScale = Math.Max(0.35, SmoothStep01(1200.0, 12000.0, qBar));
		float aoaDeg = Math.AbsFloat(aoaRad) * Math.RAD2DEG;
		float aoaScale = Math.Clamp(1.0 - Math.Max(0.0, aoaDeg - m_fRollFalloffAoADeg) / Math.Max(m_fRollFalloffSpanDeg, 1.0), 0.32, 1.0);
		float transScale = 1.0 - 0.16 * SmoothStep01(0.88, 1.05, mach) * (1.0 - 0.35 * SmoothStep01(1.08, 1.35, mach));
		float inertiaScale = 1.0 / Math.Sqrt(Math.Max(scaleRoll, 0.70));
		return m_fMaxRollRateDegS * Math.DEG2RAD * qScale * aoaScale * transScale * inertiaScale;
	}

	//------------------------------------------------------------------------------------------------
	//! Progressive CTOL -> semi-jetborne -> hover schedule: main nozzle vector angle (deg), 0 at CTOL
	//! and m_fNozzleMaxAngleDeg once conversion reaches m_fNozzleFullBlend.
	float ComputeNozzleAngleDeg(float stovlBlend)
	{
		float full = Math.Max(m_fNozzleFullBlend, 0.05);
		return m_fNozzleMaxAngleDeg * SmoothStep01(0.0, full, Math.Clamp(stovlBlend, 0.0, 1.0));
	}

	//------------------------------------------------------------------------------------------------
	//! Lift-fan clutch authority (0..1): engages progressively through the semi-jetborne region
	//! between m_fLiftFanEngageStart and m_fLiftFanEngageEnd.
	float ComputeLiftFanAuthority(float stovlBlend)
	{
		float a = Math.Clamp(m_fLiftFanEngageStart, 0.0, 0.9);
		float b = Math.Max(m_fLiftFanEngageEnd, a + 0.05);
		return SmoothStep01(a, b, Math.Clamp(stovlBlend, 0.0, 1.0));
	}

	//------------------------------------------------------------------------------------------------
	//! Forward component of the F135 main nozzle in the CTOL/semi-jetborne region. Rotates down with
	//! the nozzle schedule while the lift fan diverts shaft power; zero once fully vectored/hovering.
	float ComputeForwardThrustFactor(float stovlBlend)
	{
		float b = Math.Clamp(stovlBlend, 0.0, 1.0);
		float nozzleRad = Math.Clamp(ComputeNozzleAngleDeg(b) * Math.DEG2RAD, 0.0, 1.75);
		float fanAuth = ComputeLiftFanAuthority(b);
		return Math.Clamp(Math.Cos(nozzleRad) * (1.0 - 0.30 * fanAuth), 0.0, 1.0);
	}

	//------------------------------------------------------------------------------------------------
	//! Non-linear Pratt & Whitney F135-PW-600 turbofan spool dynamics with 0.22 s AB light-off delay.
	float ComputeNonLinearSpool(float currentRpm, float targetRpm, float engineStart, float dt, inout float abLightDelay)
	{
		float abDelay = Math.Max(m_fAbLightDelayS, 0.0);
		if (engineStart <= 0.01 && targetRpm <= 0.01)
		{
			abLightDelay = 0.0;
			return Math.Max(0.0, currentRpm - dt * Math.Max(m_fSpoolRunDown, 0.01));
		}

		float effTarget = targetRpm;
		if (effTarget > 1.005)
		{
			if (currentRpm >= 0.96 && abLightDelay < abDelay)
			{
				abLightDelay = Math.Min(abDelay, abLightDelay + dt);
				if (abLightDelay < abDelay)
					effTarget = 1.0;
			}
		}
		else
		{
			abLightDelay = Math.Max(0.0, abLightDelay - dt * 2.0);
		}

		if (effTarget > currentRpm)
		{
			float accelRate = m_fSpoolAccelMid;
			if (currentRpm < 0.65)
				accelRate = m_fSpoolAccelLow;
			else if (currentRpm >= 1.0)
				accelRate = m_fSpoolAccelAb;

			return currentRpm + Math.Min(effTarget - currentRpm, Math.Max(accelRate, 0.01) * dt) * Math.Max(engineStart, 0.0);
		}

		if (effTarget < currentRpm)
		{
			float decelRate = m_fSpoolDecelDry;
			if (currentRpm > 1.0)
				decelRate = m_fSpoolDecelAb;

			return Math.Max(0.0, currentRpm - Math.Min(currentRpm - effTarget, Math.Max(decelRate, 0.01) * dt));
		}

		return currentRpm;
	}

	//------------------------------------------------------------------------------------------------
	void ComputeAeroCoeffs(float aoaRad, float mach, float gearAnim, float stovlBlend, bool baysOpen, bool airBrake, float extCD0, float aglM, out float cl, out float cd, float betaRad = 0.0, float asymNorm = 0.0)
	{
		float aa = Math.AbsFloat(aoaRad);
		float clAlpha = ComputeLiftSlope(mach);
		float sinA = Math.Sin(aa);
		float cosA = Math.Cos(aa);

		// Polhamus potential + LEX leading-edge vortex lift
		float vortexFade = 1.0 - SmoothStep01(36.0 * Math.DEG2RAD, 55.0 * Math.DEG2RAD, aa);
		float clPot = clAlpha * sinA * cosA;
		float clVort = m_fVortexKv * sinA * sinA * cosA * vortexFade;
		float clMag = clPot + clVort;

		// Post-52 deg stall drop-off
		if (aa > 52.0 * Math.DEG2RAD)
			clMag = clMag * Math.Max(0.55, 1.0 - (aa - 52.0 * Math.DEG2RAD) * 1.6);

		if (aoaRad < 0.0)
			cl = -clMag;
		else
			cl = clMag;

		cl = cl + m_fCL0 * Math.Clamp(1.0 - aa / 0.65, 0.0, 1.0);
		cl = cl + m_fGearCLBonus * (1.0 - gearAnim) * Math.Clamp(1.0 - aa / 0.50, 0.0, 1.0);

		// Induced drag factor k = 1 / (pi * AR * e) with supersonic growth
		float ar = (m_fWingSpan * m_fWingSpan) / Math.Max(m_fWingArea, 1.0);
		float k = (1.0 / (Math.PI * Math.Max(ar, 0.5) * Math.Max(m_fOswaldE, 0.3))) * (1.0 + 0.55 * SmoothStep01(0.88, 1.35, mach));

		// Wieselsberger ground effect within one wingspan (tapered in pure vertical STOVL hover)
		float inducedScale = 1.0;
		if (aglM < m_fWingSpan)
		{
			float wingGeMask = 1.0 - 0.70 * Math.Clamp(stovlBlend, 0.0, 1.0);
			float ge = Math.Clamp(1.0 - aglM / Math.Max(m_fWingSpan, 1.0), 0.0, 1.0) * wingGeMask;
			cl = cl * (1.0 + m_fGroundEffectLiftGain * ge);
			inducedScale = 1.0 - m_fGroundEffectInducedReduction * ge;
		}

		float effExtCD0 = Math.Max(extCD0, 0.0) * (1.0 + 0.85 * SmoothStep01(0.88, 1.18, mach));
		float inducedDrag = k * cl * cl * inducedScale;
		float waveDrag = ComputeWaveDrag(mach);
		float highAlphaDrag = 0.65 * Math.AbsFloat(cl) * sinA * SmoothStep01(0.24, 0.78, aa);
		float vortexBurstDrag = 0.32 * SmoothStep01(34.0 * Math.DEG2RAD, 52.0 * Math.DEG2RAD, aa) * sinA;
		float sinB = Math.Sin(Math.AbsFloat(betaRad));
		float betaDrag = 0.35 * sinB * sinB;
		float trimDrag = 0.14 * Math.AbsFloat(ComputeTransonicCmShift(mach)) * (1.0 + 0.35 * Math.AbsFloat(cl));
		float asymDrag = 0.0028 * Math.Clamp(Math.AbsFloat(asymNorm), 0.0, 2.0);

		float bayDrag = 0.0;
		if (baysOpen)
			bayDrag = 0.014;

		float abDrag = 0.0;
		if (airBrake)
			abDrag = 0.14 * (1.0 - 0.30 * SmoothStep01(0.85, 1.25, mach));

		cd = m_fCD0Clean + effExtCD0 + waveDrag + inducedDrag + highAlphaDrag + vortexBurstDrag + betaDrag + trimDrag + asymDrag + m_fGearDragCD0 * (1.0 - gearAnim) + bayDrag + m_fStovlDragCD0 * stovlBlend + abDrag;
	}

	//------------------------------------------------------------------------------------------------
	//! Computes dry MIL thrust component (used for both dry-only thrust and TSFC split).
	//! Scales with pressure ratio delta and ambient temperature ratio theta (hot-day derating).
	float ComputeDryThrustMaxN(float altM, float mach, float slTempC = 15.0, float slPressPa = 101325.0)
	{
		float delta = F35R_Atmosphere.GetPressureRatio(altM, slTempC, slPressPa);
		float theta = F35R_Atmosphere.GetTempRatio(altM, slTempC);
		float tempScale = Math.Clamp(Math.Pow(Math.Max(theta, 0.55), -0.55), 0.72, 1.18);
		return m_fThrustMilSL * Math.Pow(Math.Max(delta, 0.02), 0.72) * tempScale * (1.0 + 0.18 * mach * mach) * (1.0 - 0.34 * Math.Max(0.0, mach - 0.88));
	}

	//------------------------------------------------------------------------------------------------
	//! Computes net CTOL thrust (N) with live pressure/temperature lapse, ram recovery, and FADEC limiter.
	float ComputeThrustN(float rpm, float altM, float mach, float casMs, float stovlBlend, float slTempC = 15.0, float slPressPa = 101325.0)
	{
		if (rpm <= 0.05)
			return 0.0;

		float dryMax = ComputeDryThrustMaxN(altM, mach, slTempC, slPressPa);
		float thrust;
		if (rpm <= 1.0)
		{
			thrust = dryMax * rpm * rpm;
		}
		else
		{
			float delta = F35R_Atmosphere.GetPressureRatio(altM, slTempC, slPressPa);
			float theta = F35R_Atmosphere.GetTempRatio(altM, slTempC);
			float abTempScale = Math.Clamp(Math.Pow(Math.Max(theta, 0.55), -0.45), 0.76, 1.16);
			float dsiRecov = 1.0 - 0.14 * SmoothStep01(1.35, 1.62, mach);
			float abMax = m_fThrustAbSL * Math.Pow(Math.Max(delta, 0.02), 0.68) * abTempScale * dsiRecov * (1.0 + 0.55 * Math.Pow(Math.Max(mach, 0.0), 1.35));
			thrust = dryMax + (abMax - dryMax) * Math.Clamp((rpm - 1.0) * 2.0, 0.0, 1.0);
		}

		// FADEC placard limiter (smoothly tapers thrust past M 1.60 or 700 KCAS)
		float casKts = F35R_Atmosphere.MsToKts(casMs);
		float limMach = 1.0 - SmoothStep01(m_fPlacardMach, m_fPlacardMach + 0.06, mach);
		float limCas = 1.0 - SmoothStep01(m_fPlacardCasKts, m_fPlacardCasKts + 25.0, casKts);
		thrust = thrust * Math.Min(limMach, limCas);

		// Progressive nozzle vectoring: forward component rotates down into the semi-jetborne lift split.
		return thrust * ComputeForwardThrustFactor(stovlBlend);
	}

	//------------------------------------------------------------------------------------------------
	//! Computes available Rolls-Royce LiftSystem total vertical thrust (N), incl. delta/theta lapse,
	//! jet-induced suckdown, fuselage fountain lift, and wind-coupled Hot Gas Ingestion (HGI).
	//! `relWindFwdMs`: negative = tailwind; positive = headwind.
	float ComputeMaxHoverThrustN(float rpm, float altM, float aglM, float hoverHealth, float slTempC = 15.0, float slPressPa = 101325.0, float relWindFwdMs = 0.0, float relWindSideMs = 0.0, float bankRad = 0.0)
	{
		float delta = F35R_Atmosphere.GetPressureRatio(altM, slTempC, slPressPa);
		float theta = F35R_Atmosphere.GetTempRatio(altM, slTempC);
		float hovTempScale = Math.Clamp(Math.Pow(Math.Max(theta, 0.55), -0.65), 0.70, 1.16);

		// Jet-induced suckdown (peaks ~-7.5% at 3-6 m AGL)
		float nearGnd = 1.0 - SmoothStep01(0.0, 4.0, aglM);
		float suckBell = SmoothStep01(0.0, 4.0, aglM) * (1.0 - SmoothStep01(5.0, 16.0, aglM)) + 0.45 * nearGnd;
		float suckLoss = m_fHoverSuckdownPeak * Math.Clamp(suckBell, 0.0, 1.0);

		// Fuselage fountain lift below 5 m AGL when wings level in calm air
		float bankAtten = 1.0 - SmoothStep01(0.10, 0.32, Math.AbsFloat(bankRad));
		float windSpd = Math.Sqrt(relWindFwdMs * relWindFwdMs + relWindSideMs * relWindSideMs);
		float windAtten = 1.0 - SmoothStep01(4.0, 14.0, windSpd);
		float fountainGain = m_fHoverFountainGain * (1.0 - SmoothStep01(0.0, 5.0, aglM)) * bankAtten * windAtten;

		// Base + tailwind/crosswind Hot Gas Ingestion (HGI) below 14 m AGL
		float baseHgi = m_fHoverHgiBase * (1.0 - SmoothStep01(0.0, 3.5, aglM));
		float lowAlt = 1.0 - SmoothStep01(2.0, 14.0, aglM);
		float tailPen = m_fHoverHgiTailwind * SmoothStep01(1.5, 12.0, Math.Max(0.0, -relWindFwdMs)) * lowAlt;
		float xwPen = m_fHoverHgiCrosswind * SmoothStep01(5.0, 16.0, Math.AbsFloat(relWindSideMs)) * lowAlt;

		float geFactor = Math.Clamp(1.0 - suckLoss + fountainGain - baseHgi - tailPen - xwPen, 0.80, 1.04);
		return m_fThrustHoverSL * Math.Pow(Math.Max(delta, 0.02), 0.75) * hovTempScale * Math.Clamp(rpm, 0.0, 1.0) * hoverHealth * geFactor;
	}

	//------------------------------------------------------------------------------------------------
	//! Computes LiftFan inlet momentum (ram) drag (N) during STOVL conversion & SRVL.
	float ComputeStovlRamDragN(float maxVertHoverN, float aSpeedMs, float stovlBlend)
	{
		if (stovlBlend <= 0.01 || aSpeedMs <= 1.0)
			return 0.0;

		float mDotFan = (Math.Max(maxVertHoverN, 0.0) * Math.Clamp(m_fLiftFanMassFlowFrac, 0.05, 0.95)) / Math.Max(m_fLiftFanExitVelocityMs, 50.0);
		return Math.Clamp(mDotFan * aSpeedMs * Math.Clamp(stovlBlend, 0.0, 1.0), 0.0, 48000.0);
	}

	//------------------------------------------------------------------------------------------------
	//! Deterministic LEX vortex-asymmetry wing rock roll acceleration (rad/s^2) in 26..46 deg AoA.
	float ComputeWingRockRollAccel(float aoaRad, float qBar, float phaseRad, bool proMode)
	{
		float aoaDeg = Math.AbsFloat(aoaRad) * Math.RAD2DEG;
		float env = SmoothStep01(26.0, 35.0, aoaDeg) * (1.0 - SmoothStep01(44.0, 52.0, aoaDeg));
		if (env <= 0.001)
			return 0.0;

		float clawDamp = 0.15;
		if (proMode)
			clawDamp = 1.0;

		return clawDamp * env * Math.Clamp(qBar / 14000.0, 0.2, 1.2) * 0.42 * Math.Sin(phaseRad);
	}

	//------------------------------------------------------------------------------------------------
	//! Computes total fuel flow (kg/s) using Mach/temperature-scaled dry/AB TSFC and STOVL lift demand.
	float ComputeFuelFlowKgS(float rpm, float dryThrustN, float totalThrustN, float stovlBlend, float hoverDemand, float mach = 0.0, float altM = 0.0, float slTempC = 15.0)
	{
		float ctolFlow = m_fIdleFuelFlowKgS;
		float dryN = Math.Max(dryThrustN, 0.0);
		float abN = Math.Max(totalThrustN - dryN, 0.0);
		float theta = F35R_Atmosphere.GetTempRatio(altM, slTempC);
		float sqrtTheta = Math.Sqrt(Math.Max(theta, 0.55));
		float dryScale = (1.0 + 0.24 * Math.Max(mach, 0.0)) * Math.Clamp(sqrtTheta, 0.85, 1.12);
		float abScale = (1.0 + 0.18 * Math.Max(mach, 0.0)) * Math.Clamp(sqrtTheta, 0.86, 1.10);
		float thrustFlow = dryN * m_fTsfcDry * dryScale + abN * m_fTsfcAb * abScale;
		if (thrustFlow > ctolFlow)
			ctolFlow = thrustFlow;

		if (stovlBlend > 0.01)
		{
			float hoverFlow = m_fHoverFuelFlowKgS * Math.Clamp(hoverDemand, 0.2, 1.0);
			return Math.Max(m_fIdleFuelFlowKgS, ctolFlow * (1.0 - stovlBlend) + hoverFlow * stovlBlend);
		}

		return ctolFlow;
	}

	//------------------------------------------------------------------------------------------------
	bool CanConvertByCas(float tasMs, float altM, float slTempC = 15.0, float slPressPa = 101325.0)
	{
		float casKts = F35R_Atmosphere.MsToKts(F35R_Atmosphere.TasToCas(tasMs, altM, slTempC, slPressPa));
		return casKts <= m_fStovlMaxCasKts;
	}

	//------------------------------------------------------------------------------------------------
	//! Weight-adaptive On-Speed AoA for Power Approach mode (10.5..13.0 deg).
	float ComputeOnSpeedAoADeg(float grossMassKg)
	{
		return Math.Clamp(11.0 + (grossMassKg - 16500.0) * 0.00035, 10.5, 13.0);
	}

	//------------------------------------------------------------------------------------------------
	void UpdateTelemetry(float grossMassKg, float storesMassKg, float extCD0, float mach, float casMs, float tasMs, float rho, float qPa, float thrustN, float fuelFlowKgS, float maxHoverThrustN, float activeGLimit)
	{
		m_fTelGrossMassKg = grossMassKg;
		m_fTelStoresMassKg = storesMassKg;
		m_fTelExtCD0 = extCD0;
		m_fTelMach = mach;
		m_fTelCasKts = F35R_Atmosphere.MsToKts(casMs);
		m_fTelTasKts = F35R_Atmosphere.MsToKts(tasMs);
		m_fTelAirDensity = rho;
		m_fTelDynamicPressure = qPa;
		m_fTelThrustN = thrustN;
		m_fTelFuelFlowKgS = fuelFlowKgS;
		m_fTelMaxHoverThrustN = maxHoverThrustN;
		m_fTelActiveGLimit = activeGLimit;
		m_fTelOnSpeedAoADeg = ComputeOnSpeedAoADeg(grossMassKg);
	}

	//------------------------------------------------------------------------------------------------
	void UpdateAtmosphereTelemetry(float oatC, float slTempC, float staticPressPa, float qnhPa, float pressAltM, float densAltM)
	{
		m_fTelOatC = oatC;
		m_fTelSlTempC = slTempC;
		m_fTelStaticPressHpa = staticPressPa * 0.01;
		m_fTelQnhHpa = qnhPa * 0.01;
		m_fTelPressAltFt = pressAltM * F35R_Atmosphere.M_TO_FT;
		m_fTelDensAltFt = densAltM * F35R_Atmosphere.M_TO_FT;
	}

	//------------------------------------------------------------------------------------------------
	void UpdateClawTelemetry(int clawMode, bool gLim, bool aoaLim, float windKts, float windDirDeg, float psMs)
	{
		m_iTelClawMode = clawMode;
		m_bTelGLimiting = gLim;
		m_bTelAoALimiting = aoaLim;
		m_fTelWindKts = windKts;
		m_fTelWindDirDeg = windDirDeg;
		m_fTelSpecificExcessPower = psMs;
	}

	//------------------------------------------------------------------------------------------------
	void UpdateStovlVectorTelemetry(float stovlBlend)
	{
		m_fTelNozzleAngleDeg = ComputeNozzleAngleDeg(stovlBlend);
		m_fTelLiftFanAuthority = ComputeLiftFanAuthority(stovlBlend);
	}

	//------------------------------------------------------------------------------------------------
	void UpdateStovlVectorTelemetryDirect(float nozzleDeg, float liftFanAuth)
	{
		m_fTelNozzleAngleDeg = nozzleDeg;
		m_fTelLiftFanAuthority = liftFanAuth;
	}

	//------------------------------------------------------------------------------------------------
	void UpdateMassAndPostTelemetry(float cgMacPct, float liftFanN, float bsmN, float rpLN, float rpRN)
	{
		m_fTelCgMacPct = cgMacPct;
		m_fTelLiftFanThrustN = liftFanN;
		m_fTel3BsmThrustN = bsmN;
		m_fTelRollPostLN = rpLN;
		m_fTelRollPostRN = rpRN;
	}

	//------------------------------------------------------------------------------------------------
	// Public telemetry & envelope getters
	//------------------------------------------------------------------------------------------------
	float GetGrossWeightKg() { return m_fTelGrossMassKg; }
	float GetStoresMassKg() { return m_fTelStoresMassKg; }
	float GetExternalDragCD0() { return m_fTelExtCD0; }
	float GetMach() { return m_fTelMach; }
	float GetCasKts() { return m_fTelCasKts; }
	float GetTasKts() { return m_fTelTasKts; }
	float GetAirDensity() { return m_fTelAirDensity; }
	float GetDynamicPressurePa() { return m_fTelDynamicPressure; }
	float GetCurrentThrustN() { return m_fTelThrustN; }
	float GetFuelFlowKgS() { return m_fTelFuelFlowKgS; }
	float GetMaxHoverThrustN() { return m_fTelMaxHoverThrustN; }
	float GetHoverThrustMargin() { return m_fTelMaxHoverThrustN - m_fTelGrossMassKg * GRAVITY; }
	float GetActiveGLimit() { return m_fTelActiveGLimit; }
	float GetOatC() { return m_fTelOatC; }
	float GetSeaLevelTempC() { return m_fTelSlTempC; }
	float GetStaticPressureHpa() { return m_fTelStaticPressHpa; }
	float GetQnhHpa() { return m_fTelQnhHpa; }
	float GetPressureAltFt() { return m_fTelPressAltFt; }
	float GetDensityAltFt() { return m_fTelDensAltFt; }
	int GetClawMode() { return m_iTelClawMode; }
	bool IsGLimiting() { return m_bTelGLimiting; }
	bool IsAoALimiting() { return m_bTelAoALimiting; }
	float GetOnSpeedAoADeg() { return m_fTelOnSpeedAoADeg; }
	float GetWindKts() { return m_fTelWindKts; }
	float GetWindDirDeg() { return m_fTelWindDirDeg; }
	void SetStovlGeIntensity(float v) { m_fTelStovlGeIntensity = Math.Clamp(v, 0.0, 1.0); }
	float GetStovlGeIntensity() { return m_fTelStovlGeIntensity; }
	float GetSpecificExcessPower() { return m_fTelSpecificExcessPower; }
	bool UseDirectHotasStick() { return m_bDirectHotasStick; }
	float GetHotasDeadzone() { return m_fHotasDeadzone; }
	float GetHotasPitchCurve() { return m_fHotasPitchCurve; }
	float GetHotasRollCurve() { return m_fHotasRollCurve; }
	float GetHotasYawCurve() { return m_fHotasYawCurve; }
	float GetMaxAoADeg() { return m_fMaxAoADeg; }
	float GetNegGLimit() { return m_fNegGLimit; }
	float GetMaxVerticalLandingKg() { return m_fMaxVerticalLandingKg; }
	float GetWingArea() { return m_fWingArea; }
	float GetWingSpan() { return m_fWingSpan; }
	float GetMeanChord() { return m_fMeanChord; }
	float GetEmptyMassKg() { return m_fEmptyMassKg; }
	float GetMaxFuelKg() { return m_fMaxFuelKg; }

	// STOVL dynamics getters (used by the modded flight step in F35R_DriftusyOverrides.c)
	float GetHoverResponseTau() { return Math.Clamp(m_fHoverResponseTau, 0.15, 3.0); }
	float GetHoverVertAccelUp() { return Math.Clamp(m_fHoverVertAccelUp, 0.5, 15.0); }
	float GetHoverVertAccelDown() { return Math.Clamp(m_fHoverVertAccelDown, 0.2, 10.0); }
	float GetHoverLateralFrac() { return Math.Clamp(m_fHoverLateralFrac, 0.1, 1.0); }
	float GetHoverLeanGain() { return Math.Clamp(m_fHoverLeanGain, 0.0, 0.08); }
	float GetHoverAttitudeGain() { return Math.Clamp(m_fHoverAttitudeGain, 0.2, 8.0); }
	float GetHoverHoldGain() { return Math.Clamp(m_fHoverHoldGain, 0.1, 3.0); }
	float GetHoverHoldMaxClimb() { return Math.Clamp(m_fHoverHoldMaxClimb, 0.2, 10.0); }
	bool UseAutoMilOnStovlExit() { return m_bAssistAutoMilStovlExit; }
	float GetNozzleAngleDeg() { return m_fTelNozzleAngleDeg; }
	float GetLiftFanAuthority() { return m_fTelLiftFanAuthority; }
	bool DebugOverlayByDefault() { return m_bDebugOverlayByDefault; }

	// Additional getters used by the clean-sheet 9-element aero, propulsion, and IFPC engines
	float GetOswaldE() { return m_fOswaldE; }
	float GetCD0Clean() { return m_fCD0Clean; }
	float GetVortexKv() { return m_fVortexKv; }
	float GetCL0() { return m_fCL0; }
	float GetGearCLBonus() { return m_fGearCLBonus; }
	float GetGroundEffectLiftGain() { return m_fGroundEffectLiftGain; }
	float GetGroundEffectInducedReduction() { return m_fGroundEffectInducedReduction; }
	float GetGearDragCD0() { return m_fGearDragCD0; }
	float GetStovlDragCD0() { return m_fStovlDragCD0; }
	float GetNozzleMaxAngleDeg() { return m_fNozzleMaxAngleDeg; }
	float GetMaxRollRateDegS() { return m_fMaxRollRateDegS; }
	float GetCgMacPct() { return m_fTelCgMacPct; }
	float GetLiftFanThrustN() { return m_fTelLiftFanThrustN; }
	float Get3BsmThrustN() { return m_fTel3BsmThrustN; }
	float GetRollPostThrustLN() { return m_fTelRollPostLN; }
	float GetRollPostThrustRN() { return m_fTelRollPostRN; }
}
