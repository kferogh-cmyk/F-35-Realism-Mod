//------------------------------------------------------------------------------------------------
//! Non-FFB HOTAS tactile-replacement buffet & sensory feedback engine driven directly by F35_EFM.
//! Local pilot only (never instantiated on dedicated servers). Zero per-frame heap allocations.
//------------------------------------------------------------------------------------------------
class F35R_TactileFeedback
{
	protected F35EFM_ControllerComponent m_Efm;
	protected SoundComponent m_Sound;
	protected float m_fBuffetTimer;
	protected int m_iPrevThrStage = -1;
	protected bool m_bPrevAB;

	void F35R_TactileFeedback(F35EFM_ControllerComponent efm, SoundComponent snd)
	{
		m_Efm = efm;
		m_Sound = snd;
	}

	void Update(float dt)
	{
		if (!m_Efm || dt <= 0.0 || System.IsConsoleApp())
			return;
		if (!m_Efm.IsLocalPlayerPilot())
			return;

		F35EFM_TelemetryState tel = m_Efm.GetTelemetry();
		if (!tel)
			return;

		// Virtual MIL detent click & afterburner ignition thump
		float thr = m_Efm.GetThrottleInput();
		int stage = 0;
		if (thr > 0.85)
			stage = 3;
		else if (thr > 0.78)
			stage = 2;
		else if (thr > 0.05)
			stage = 1;

		if (m_iPrevThrStage >= 0 && stage != m_iPrevThrStage)
		{
			if (stage == 2)
			{
				if (m_Sound)
					m_Sound.SoundEvent("SOUND_COC_F35_SW_TOGGLE");
				SCR_CameraShakeManagerComponent.AddCameraShake(0.03, 0.025, 0.01, 0.03, 0.14);
			}
			else if (stage >= 3 && m_iPrevThrStage < 3)
			{
				SCR_CameraShakeManagerComponent.AddCameraShake(0.09, 0.07, 0.02, 0.08, 0.45);
			}
		}
		m_iPrevThrStage = stage;
		m_bPrevAB = tel.m_bAfterburner;

		// Progressive AoA / transonic shock / high-G buffet at ~11 Hz
		m_fBuffetTimer -= dt;
		if (m_fBuffetTimer > 0.0)
			return;
		m_fBuffetTimer = 0.09;

		float buffetK = Math.Clamp(tel.m_fBuffet01, 0.0, 1.0);
		if (!tel.m_bWeightOnWheels && tel.m_fAltitudeAGLM > 2.0)
		{
			float absAoa = Math.AbsFloat(tel.m_fAlphaDeg);
			if (absAoa > 13.0)
				buffetK = Math.Max(buffetK, Math.Clamp((absAoa - 13.0) / 30.0, 0.0, 0.85));

			if (tel.m_fMach > 0.94 && tel.m_fMach < 1.06)
			{
				float trans = 1.0 - Math.AbsFloat(tel.m_fMach - 1.0) / 0.06;
				buffetK = Math.Max(buffetK, trans * 0.42);
			}
		}

		if (buffetK > 0.02)
		{
			float amp = buffetK * 0.08;
			SCR_CameraShakeManagerComponent.AddCameraShake(amp, amp * 0.7, amp * 0.25, 0.08, 0.11);
		}

		// Head/camera G-slump inertia & G-suit / G-strain audio cues under sustained load
		if (tel.m_fNz > 4.2)
		{
			float gExcess = Math.Clamp((tel.m_fNz - 4.2) / 3.5, 0.0, 1.0);
			SCR_CameraShakeManagerComponent.AddCameraShake(gExcess * 0.035, gExcess * 0.025, 0.01, 0.06, 0.10);
			if (m_Sound)
			{
				m_Sound.SoundEvent("SOUND_COC_F35_GSUIT");
				if (tel.m_fNz > 5.8)
					m_Sound.SoundEvent("SOUND_COC_F35_GSTRAIN");
			}
		}
	}
}
