//------------------------------------------------------------------------------------------------
//! Non-FFB HOTAS tactile-replacement buffet & sensory feedback engine extending `COC_F35_PilotFx`.
//! Strictly gated on `F35R_GetFlightModel() != null` so vanilla Driftusy jets bypass completely.
//!
//! Replaces Driftusy's legacy `speed/340` buffet with:
//!  1. Progressive AoA buffet ladder (onset 13-18 deg, LEX vortex 19-34 deg, burst 35-50 deg)
//!  2. True-Mach temperature-corrected transonic shock buffet (M 0.94..1.05)
//!  3. CLAW envelope boundary micro-bumps (G-LIM & AoA-LIM rising edges)
//!  4. Virtual MIL detent click + afterburner ignition kick on throttle stage crossings
//!  5. Dynamic-pressure-scaled speedbrake, weapon-bay, high-G, runway roll, and gun recoil rumble
//------------------------------------------------------------------------------------------------
modded class COC_F35_PilotFx
{
	protected float m_fF35RBuffetT;
	protected int m_iF35RPrevThrStage = -1;
	protected bool m_bF35RPrevGLim;
	protected bool m_bF35RPrevAoALim;

	//------------------------------------------------------------------------------------------------
	override void Update(float dt)
	{
		if (!m_Flight || dt <= 0)
		{
			super.Update(dt);
			return;
		}

		F35R_FlightModelComponent fm = m_Flight.F35R_GetFlightModel();
		if (!fm)
		{
			super.Update(dt);
			return;
		}

		// Suppress Driftusy's legacy buffet & AB kick inside super.Update while keeping vignette,
		// G-suit hiss, G-strain breaths, and touchdown thump intact.
		m_fBuffetT = 99.0;
		bool abNow = m_Flight.m_fRpm > 1.04;
		m_bAb = abNow;

		super.Update(dt);

		bool onWheels = m_Flight.m_bWeightOnWheels;
		bool air = !onWheels && m_Flight.m_fAGL > 2.0;
		float speed = m_Flight.GetVelocity().Length();
		float qBar = fm.GetDynamicPressurePa();
		float qFactor = Math.Clamp(qBar / 18000.0, 0.25, 1.35);

		// --- Non-FFB Virtual MIL Detent & AB Ignition Tactile Cues ---
		int thrStage = m_Flight.F35R_GetThrottleStage();
		if (m_iF35RPrevThrStage >= 0 && thrStage != m_iF35RPrevThrStage)
		{
			if (thrStage == 2)
			{
				if (m_Sound)
					m_Sound.SoundEvent("SOUND_COC_F35_SW_TOGGLE");

				SCR_CameraShakeManagerComponent.AddCameraShake(0.03, 0.025, 0.01, 0.03, 0.14);
			}
			else if (thrStage >= 3 && m_iF35RPrevThrStage < 3)
			{
				SCR_CameraShakeManagerComponent.AddCameraShake(0.09, 0.07, 0.02, 0.08, 0.45);
			}
		}
		m_iF35RPrevThrStage = thrStage;

		// --- CLAW Envelope Boundary Micro-Bumps (non-FFB stick-stop feel) ---
		bool gLim = fm.IsGLimiting();
		bool aoaLim = fm.IsAoALimiting();
		if (air && ((gLim && !m_bF35RPrevGLim) || (aoaLim && !m_bF35RPrevAoALim)))
			SCR_CameraShakeManagerComponent.AddCameraShake(0.045, 0.055, 0.01, 0.04, 0.16);

		m_bF35RPrevGLim = gLim;
		m_bF35RPrevAoALim = aoaLim;

		// --- DCS Buffet Engine (0.09 s cadence) ---
		m_fF35RBuffetT -= dt;
		if (m_fF35RBuffetT > 0.0)
			return;

		m_fF35RBuffetT = 0.09;
		float buffetK = 0.0;

		if (air)
		{
			float aoaDeg = Math.AbsFloat(m_Flight.m_fAoA) * Math.RAD2DEG;
			float mach = fm.GetMach();
			float g = Math.AbsFloat(m_Flight.m_fG);
			float gLimit = Math.Max(fm.GetActiveGLimit(), 3.0);

			// 1. Progressive AoA buffet ladder (scaled by dynamic pressure)
			float aoaBuffet = 0.0;
			if (aoaDeg > 13.0)
			{
				aoaBuffet = 0.16 * COC_F35_FlightComponent.SmoothStep(13.0, 18.0, aoaDeg);
				aoaBuffet += 0.30 * COC_F35_FlightComponent.SmoothStep(19.0, 34.0, aoaDeg);
				aoaBuffet += 0.44 * COC_F35_FlightComponent.SmoothStep(35.0, 50.0, aoaDeg);
				aoaBuffet *= qFactor;
			}
			buffetK = Math.Max(buffetK, aoaBuffet);

			// 2. True-Mach transonic shock buffet
			float transBuffet = 0.58 * COC_F35_FlightComponent.SmoothStep(0.94, 0.99, mach) * (1.0 - COC_F35_FlightComponent.SmoothStep(1.01, 1.06, mach));
			buffetK = Math.Max(buffetK, transBuffet);

			// 3. High-G structural airframe tremor
			float gTremor = 0.38 * COC_F35_FlightComponent.SmoothStep(4.5, gLimit, g) * Math.Clamp(qBar / 14000.0, 0.3, 1.1);
			buffetK = Math.Max(buffetK, gTremor);

			// 4. Speedbrake & weapon-bay qBar aerodynamic rumble
			if (m_Flight.IsAirBrake())
				buffetK = Math.Max(buffetK, 0.36 * Math.Clamp(qBar / 20000.0, 0.15, 1.25));

			if (m_Flight.HasFlag(COC_F35_FlightComponent.F_BAYS))
				buffetK = Math.Max(buffetK, 0.18 * Math.Clamp(qBar / 22000.0, 0.10, 1.15));

			// 5. Gear extended fast, STOVL lift-fan hum & low-AGL fountain/HGI rumble
			buffetK = Math.Max(buffetK, 0.28 * (1.0 - m_Flight.m_fGearAnim) * COC_F35_FlightComponent.SmoothStep(95.0, 130.0, speed));
			buffetK = Math.Max(buffetK, 0.08 * m_Flight.m_fStovlBlend * Math.Clamp(m_Flight.m_fRpm, 0.0, 1.0));
			float stovlGe = fm.GetStovlGeIntensity();
			if (stovlGe > 0.02)
				buffetK = Math.Max(buffetK, 0.10 + 0.22 * stovlGe);
		}
		else if (onWheels)
		{
			buffetK = 0.25 * COC_F35_FlightComponent.SmoothStep(15.0, 70.0, speed);
		}

		// 6. GAU-22/A 25 mm cannon recoil buffet
		if (m_Weapons && m_Weapons.m_bGunFiring)
			buffetK = Math.Max(buffetK, 0.50 - 0.30 * m_Flight.m_fStovlBlend);

		if (buffetK >= 0.035)
		{
			buffetK = Math.Clamp(buffetK, 0.0, 1.25);
			SCR_CameraShakeManagerComponent.AddCameraShake(0.014 + 0.082 * buffetK, 0.028 + 0.155 * buffetK, 0.025, 0.045, 0.11);
		}
	}
}
