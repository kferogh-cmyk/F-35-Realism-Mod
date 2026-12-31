//------------------------------------------------------------------------------------------------
[ComponentEditorProps(category: "F35R/Warnings", description: "Local-pilot-only G-force, G-LOC, redout, and OBOGS hypoxia physiology simulation.")]
class F35R_PhysiologyComponentClass : ScriptComponentClass
{
}

//------------------------------------------------------------------------------------------------
//! Client-side pilot physiology simulation (zero network traffic, skipped on dedicated servers).
//! Models Combat Edge G-suit + AGSM tolerance, sustained positive-G greyout/blackout/G-LOC,
//! negative-G redout, and altitude/OBOGS hypoxia degrading G tolerance.
//------------------------------------------------------------------------------------------------
class F35R_PhysiologyComponent : ScriptComponent
{
	[Attribute("4.8", UIWidgets.Slider, "Sustained positive G threshold (with Combat Edge G-suit).", "2.5 7.5 0.1", category: "F35R Physiology")]
	protected float m_fPosGThreshold;

	[Attribute("-1.8", UIWidgets.Slider, "Sustained negative G redout threshold.", "-4.0 -0.5 0.1", category: "F35R Physiology")]
	protected float m_fNegGThreshold;

	[Attribute("4.5", UIWidgets.Slider, "G-LOC unconscious recovery duration, s.", "2.0 10.0 0.5", category: "F35R Physiology")]
	protected float m_fGLocDurationS;

	protected F35EFM_ControllerComponent m_Efm;
	protected F35R_SystemsManagerComponent m_Sys;

	protected float m_fGReserve = 1.0;		// 1.0 = full consciousness, 0.0 = blackout
	protected float m_fRedout;				// 0.0 .. 1.0
	protected float m_fHypoxia;				// 0.0 .. 1.0
	protected float m_fGLocTimer;			// > 0 while unconscious

	protected PanelWidget m_wOverlay;
	protected bool m_bOverlayVisible;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		if (System.IsConsoleApp())
			return;

		m_Efm = F35EFM_ControllerComponent.Cast(owner.FindComponent(F35EFM_ControllerComponent));
		m_Sys = F35R_SystemsManagerComponent.Cast(owner.FindComponent(F35R_SystemsManagerComponent));

		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		DestroyOverlay();
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (System.IsConsoleApp())
			return;

		bool activePilot = m_Efm && m_Efm.IsLocalPlayerPilot();
		if (!activePilot)
		{
			m_fGReserve = 1.0;
			m_fRedout = 0.0;
			m_fHypoxia = 0.0;
			m_fGLocTimer = 0.0;
			SetOverlayVisible(false);
			return;
		}

		float dt = Math.Min(timeSlice, 0.1);
		if (dt <= 0.0)
			return;

		// --- Altitude / OBOGS Hypoxia ---
		float altM = Math.Max(owner.GetOrigin()[1], 0.0);
		float obogsPct = 94.0;
		if (m_Sys)
			obogsPct = m_Sys.GetObogsPct();

		if (altM > 3050.0 && obogsPct < 75.0)
			m_fHypoxia = Math.Clamp(m_fHypoxia + 0.025 * dt, 0.0, 1.0);
		else
			m_fHypoxia = Math.Clamp(m_fHypoxia - 0.12 * dt, 0.0, 1.0);

		// --- Positive G / G-LOC ---
		F35EFM_TelemetryState tel = m_Efm.GetTelemetry();
		float g = 1.0;
		if (tel)
			g = tel.m_fNz;
		float effThresh = Math.Max(2.5, m_fPosGThreshold - m_fHypoxia * 2.2);

		if (m_fGLocTimer > 0.0)
		{
			m_fGLocTimer = Math.Max(0.0, m_fGLocTimer - dt);
			m_fGReserve = Math.Clamp(m_fGReserve + 0.14 * dt, 0.0, 0.45);
		}
		else if (g > effThresh)
		{
			float excess = g - effThresh;
			float drain = Math.Pow(excess, 1.55) * 0.085 * dt;
			m_fGReserve = Math.Clamp(m_fGReserve - drain, 0.0, 1.0);
			if (m_fGReserve <= 0.02)
				m_fGLocTimer = m_fGLocDurationS;
		}
		else
		{
			float recRate = 0.22 * (1.0 - m_fHypoxia * 0.55);
			m_fGReserve = Math.Clamp(m_fGReserve + recRate * dt, 0.0, 1.0);
		}

		// --- Negative G / Redout ---
		if (g < m_fNegGThreshold)
		{
			float negExcess = Math.AbsFloat(g - m_fNegGThreshold);
			m_fRedout = Math.Clamp(m_fRedout + negExcess * 0.32 * dt, 0.0, 1.0);
		}
		else
		{
			m_fRedout = Math.Clamp(m_fRedout - 0.45 * dt, 0.0, 1.0);
		}

		UpdateOverlay();
	}

	//------------------------------------------------------------------------------------------------
	protected void EnsureOverlay()
	{
		if (m_wOverlay)
			return;

		WorkspaceWidget ws = GetGame().GetWorkspace();
		if (!ws)
			return;

		WidgetFlags flags = WidgetFlags.IGNORE_CURSOR | WidgetFlags.NOFOCUS;
		m_wOverlay = PanelWidget.Cast(ws.CreateWidget(WidgetType.PanelWidgetTypeID, flags, new Color(0, 0, 0, 0), 40));
		if (!m_wOverlay)
			return;

		FrameSlot.SetAnchorMin(m_wOverlay, 0, 0);
		FrameSlot.SetAnchorMax(m_wOverlay, 1, 1);
		FrameSlot.SetOffsets(m_wOverlay, 0, 0, 0, 0);
		m_wOverlay.SetVisible(false);
		m_bOverlayVisible = false;
	}

	//------------------------------------------------------------------------------------------------
	protected void SetOverlayVisible(bool vis)
	{
		if (!m_wOverlay || m_bOverlayVisible == vis)
			return;

		m_wOverlay.SetVisible(vis);
		m_bOverlayVisible = vis;
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateOverlay()
	{
		float blackAlpha = Math.Max(1.0 - m_fGReserve, m_fHypoxia * 0.85);
		if (m_fGLocTimer > 0.0)
			blackAlpha = 0.98;

		float redAlpha = m_fRedout * 0.88;

		if (blackAlpha < 0.02 && redAlpha < 0.02)
		{
			SetOverlayVisible(false);
			return;
		}

		EnsureOverlay();
		if (!m_wOverlay)
			return;

		if (redAlpha > blackAlpha)
			m_wOverlay.SetColor(new Color(0.55, 0.02, 0.02, Math.Clamp(redAlpha, 0.0, 0.92)));
		else
			m_wOverlay.SetColor(new Color(0.0, 0.0, 0.0, Math.Clamp(blackAlpha, 0.0, 0.98)));

		SetOverlayVisible(true);
	}

	//------------------------------------------------------------------------------------------------
	protected void DestroyOverlay()
	{
		if (m_wOverlay)
		{
			m_wOverlay.RemoveFromHierarchy();
			m_wOverlay = null;
		}
		m_bOverlayVisible = false;
	}

	//------------------------------------------------------------------------------------------------
	// Public Telemetry Getters
	//------------------------------------------------------------------------------------------------
	float GetGReserve() { return m_fGReserve; }
	float GetRedout() { return m_fRedout; }
	float GetHypoxia() { return m_fHypoxia; }
	bool IsGLoc() { return m_fGLocTimer > 0.0; }
}
