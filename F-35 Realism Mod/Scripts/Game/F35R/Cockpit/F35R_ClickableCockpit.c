//------------------------------------------------------------------------------------------------
//! DCS-style clickable cockpit controller for the F-35B (local pilot only, zero replication).
//!
//! Input architecture (fixes all 5 root causes documented in COCKPIT_AUDIT.md):
//!   - Registers `InputManager.AddActionListener("F35_ToggleCockpitCursor", EActionTrigger.DOWN, ...)`
//!     when the local player enters the pilot seat and cleanly removes it on exit/delete.
//!   - Activates `F35_PilotCockpitContext` (Priority 45, Overlay) ONLY while the local player is
//!     seated in first-person inside this F-35 (beats CharacterFreelookMouseContext at Priority 40
//!     so holding Left Alt / KC_LMENU never swallows Alt+C).
//!   - Activates `F35R_CockpitCursorContext` (Priority 60, Overlay | CursorVisible) ONLY when
//!     cursor mode is ON and no menu is open (blocks camera look / freelook / action menu while
//!     Overlay keeps F35EFM_FlightContext at Priority 25 alive underneath).
//!   - Performs 1:1 Möller-Trumbore ray-quad UV intersection against the 3D PCD screen quad AND
//!     closest-point ray checks against all 23 physical 3D cockpit hotspots in F35R_CockpitHotspots.
//!
//! Zero per-frame heap allocations.
//------------------------------------------------------------------------------------------------
class F35R_ClickableCockpit
{
	protected IEntity m_Owner;
	protected F35EFM_ControllerComponent m_Efm;
	protected F35R_SystemsManagerComponent m_Sys;
	protected F35R_TouchscreenPCD m_PCD;

	protected bool m_bCursorMode;
	protected bool m_bListenerBound;
	protected bool m_bPrevLmb;
	protected bool m_bPrevRmb;
	protected int m_iHoverHotspot = -1;
	protected bool m_bHoverPcd3D;
	protected float m_fHoverPcdU;
	protected float m_fHoverPcdV;
	protected string m_sHoverTooltip = "";

	//------------------------------------------------------------------------------------------------
	void F35R_ClickableCockpit(IEntity owner, F35EFM_ControllerComponent efm, F35R_SystemsManagerComponent sys)
	{
		m_Owner = owner;
		m_Efm = efm;
		m_Sys = sys;
	}

	void SetPCD(F35R_TouchscreenPCD pcd)
	{
		m_PCD = pcd;
	}

	bool IsCursorMode()
	{
		return m_bCursorMode;
	}

	int GetHoveredHotspot()
	{
		return m_iHoverHotspot;
	}

	bool IsHoveringInteractable()
	{
		return (m_iHoverHotspot >= 0 || m_bHoverPcd3D);
	}

	string GetHoverTooltip()
	{
		return m_sHoverTooltip;
	}

	void SetCursorMode(bool on)
	{
		m_bCursorMode = on;
		if (!on)
		{
			m_iHoverHotspot = -1;
			m_bHoverPcd3D = false;
			m_sHoverTooltip = "";
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void BindListener(bool bind)
	{
		if (bind == m_bListenerBound || System.IsConsoleApp())
			return;
		InputManager im = GetGame().GetInputManager();
		if (!im)
			return;

		if (bind)
			im.AddActionListener("F35_ToggleCockpitCursor", EActionTrigger.DOWN, OnToggleCursorAction);
		else
			im.RemoveActionListener("F35_ToggleCockpitCursor", EActionTrigger.DOWN, OnToggleCursorAction);

		m_bListenerBound = bind;
	}

	//------------------------------------------------------------------------------------------------
	protected void OnToggleCursorAction(float value, EActionTrigger reason)
	{
		if (!m_Efm || !m_Efm.IsLocalPlayerPilot())
			return;

		MenuManager mm = GetGame().GetMenuManager();
		if (mm && mm.IsAnyMenuOpen())
			return;

		if (IsPilotThirdPerson())
			return;

		SetCursorMode(!m_bCursorMode);
		if (m_Sys)
			m_Sys.PlaySwitchClickSound();
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsPilotThirdPerson()
	{
		if (!m_Efm)
			return false;
		ChimeraCharacter ch = ChimeraCharacter.Cast(m_Efm.GetPilotEntity());
		if (!ch)
			return false;
		CharacterControllerComponent cc = ch.GetCharacterController();
		if (!cc)
			return false;
		return cc.IsInThirdPersonView();
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsPilotAlive()
	{
		if (!m_Efm)
			return false;
		ChimeraCharacter ch = ChimeraCharacter.Cast(m_Efm.GetPilotEntity());
		if (!ch)
			return false;
		CharacterControllerComponent cc = ch.GetCharacterController();
		if (!cc)
			return true;
		if (cc.IsDead() || cc.IsUnconscious())
			return false;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	void Destroy()
	{
		BindListener(false);
		SetCursorMode(false);
	}

	//------------------------------------------------------------------------------------------------
	void Update(float dt)
	{
		if (System.IsConsoleApp() || !m_Owner || !m_Efm || !m_Sys)
			return;

		bool localPilot = m_Efm.IsLocalPlayerPilot();
		if (!localPilot || !IsPilotAlive() || IsPilotThirdPerson())
		{
			BindListener(false);
			if (m_bCursorMode)
				SetCursorMode(false);
			return;
		}

		MenuManager mm = GetGame().GetMenuManager();
		bool menuOpen = mm && mm.IsAnyMenuOpen();
		if (menuOpen)
		{
			if (m_bCursorMode)
				SetCursorMode(false);
			return;
		}

		BindListener(true);

		InputManager im = GetGame().GetInputManager();
		if (!im)
			return;

		// Always activate pilot cockpit context (Pri 45, Overlay) while seated in first person
		// so holding Left Alt (KC_LMENU) cannot let CharacterFreelookMouseContext (Pri 40) eat Alt+C.
		im.ActivateContext("F35_PilotCockpitContext");

		if (im.GetActionValue("F35R_TogglePcdBigView") > 0.5 && m_PCD)
			m_PCD.RequestToggleBigViewDebounced();

		if (im.GetActionValue("F35R_AckMasterCaution") > 0.5)
			m_Sys.AcknowledgeMasterCaution();

		if (!m_bCursorMode)
			return;

		// Interactive cursor context (Pri 60, Overlay | CursorVisible)
		im.ActivateContext("F35R_CockpitCursorContext");
		WidgetManager.SetCursor(0);

		int mx;
		int my;
		WidgetManager.GetMousePos(mx, my);

		bool lmb = im.GetActionValue("F35R_MouseLeft") > 0.5;
		bool rmb = im.GetActionValue("F35R_MouseRight") > 0.5;
		bool lmbClick = lmb && !m_bPrevLmb;
		bool rmbClick = rmb && !m_bPrevRmb;
		m_bPrevLmb = lmb;
		m_bPrevRmb = rmb;
		float wheel = im.GetActionValue("F35R_MouseWheel");

		// 1. Check 2D Expanded PCD popup first (if visible)
		if (m_PCD && m_PCD.IsBigViewVisible())
		{
			float bu;
			float bv;
			if (m_PCD.ScreenToBigViewUV(mx, my, bu, bv))
			{
				m_iHoverHotspot = -1;
				m_bHoverPcd3D = true;
				m_fHoverPcdU = bu;
				m_fHoverPcdV = bv;
				m_sHoverTooltip = "PCD TOUCHSCREEN  |  LMB SELECT";
				if (lmbClick)
					m_PCD.HandleClickUV(bu, bv);
				return;
			}
		}

		// 2. Build camera ray in jet-local space from mouse pixel coordinates
		BaseWorld world = m_Owner.GetWorld();
		WorkspaceWidget ws = GetGame().GetWorkspace();
		if (!world || !ws)
			return;

		vector rayOriginW;
		vector rayDirW = ws.ProjScreenToWorld(ws.DPIUnscale(mx), ws.DPIUnscale(my), rayOriginW, world, -1);
		rayDirW = rayDirW.Normalized();

		vector rayO = m_Owner.CoordToLocal(rayOriginW);
		vector rayD = m_Owner.VectorToLocal(rayDirW).Normalized();

		// 3. Test 3D PCD touchscreen quad (Möller-Trumbore UV hit)
		m_bHoverPcd3D = false;
		m_iHoverHotspot = -1;
		m_sHoverTooltip = "";

		float pcdU;
		float pcdV;
		float pcdT;
		if (RayHitPcdQuad(rayO, rayD, pcdT, pcdU, pcdV))
		{
			m_bHoverPcd3D = true;
			m_fHoverPcdU = pcdU;
			m_fHoverPcdV = pcdV;
			m_sHoverTooltip = "PCD TOUCHSCREEN  |  LMB SELECT";
			if (lmbClick && m_PCD)
			{
				m_PCD.HandleClickUV(pcdU, pcdV);
				return;
			}
		}

		// 4. Test all 23 physical 3D cockpit hotspots
		int bestId = -1;
		float bestDist = 999.0;
		for (int i = 0; i < F35R_CockpitHotspots.COUNT; i++)
		{
			vector pos = F35R_CockpitHotspots.PosOf(i);
			float rad = F35R_CockpitHotspots.RadiusOf(i);
			vector rel = pos - rayO;
			float t = vector.Dot(rel, rayD);
			if (t < 0.05 || t > 2.2)
				continue;
			vector perp = rel - rayD * t;
			float d = perp.Length();
			if (d <= rad && d < bestDist)
			{
				bestDist = d;
				bestId = i;
			}
		}

		if (bestId >= 0)
		{
			m_iHoverHotspot = bestId;
			m_bHoverPcd3D = false;
			m_sHoverTooltip = BuildTooltip(bestId);
			if (lmbClick || rmbClick)
				m_Sys.ActivateHotspot(bestId, rmbClick);
			else if (Math.AbsFloat(wheel) > 0.05)
				m_Sys.ScrollHotspot(bestId, wheel);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected string BuildTooltip(int id)
	{
		string lbl = F35R_CockpitHotspots.LabelOf(id);
		string state = m_Sys.GetHotspotStateText(id);
		if (state != "")
			return lbl + "  -  " + state;
		return lbl;
	}

	//------------------------------------------------------------------------------------------------
	protected bool RayHitPcdQuad(vector o, vector d, out float outT, out float outU, out float outV)
	{
		outT = 999.0;
		outU = 0.0;
		outV = 0.0;

		vector p0 = F35R_CockpitHotspots.PCD_TL;
		vector p1 = F35R_CockpitHotspots.PCD_TR;
		vector p2 = F35R_CockpitHotspots.PCD_BR;
		vector p3 = F35R_CockpitHotspots.PCD_BL;

		float t;
		float u;
		float v;
		if (RayHitTri(o, d, p0, p1, p2, t, u, v))
		{
			outT = t;
			outU = u + v;
			outV = v;
			return true;
		}
		if (RayHitTri(o, d, p0, p2, p3, t, u, v))
		{
			outT = t;
			outU = u;
			outV = u + v;
			return true;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	protected bool RayHitTri(vector o, vector d, vector a, vector b, vector c, out float outT, out float outU, out float outV)
	{
		vector e1 = b - a;
		vector e2 = c - a;
		vector h = Vector(
			d[1] * e2[2] - d[2] * e2[1],
			d[2] * e2[0] - d[0] * e2[2],
			d[0] * e2[1] - d[1] * e2[0]
		);
		float det = vector.Dot(e1, h);
		if (Math.AbsFloat(det) < 0.00001)
			return false;
		float invDet = 1.0 / det;
		vector s = o - a;
		float u = invDet * vector.Dot(s, h);
		if (u < 0.0 || u > 1.0)
			return false;
		vector q = Vector(
			s[1] * e1[2] - s[2] * e1[1],
			s[2] * e1[0] - s[0] * e1[2],
			s[0] * e1[1] - s[1] * e1[0]
		);
		float v = invDet * vector.Dot(d, q);
		if (v < 0.0 || u + v > 1.0)
			return false;
		float t = invDet * vector.Dot(e2, q);
		if (t < 0.05 || t > 2.2)
			return false;
		outT = t;
		outU = u;
		outV = v;
		return true;
	}
}
