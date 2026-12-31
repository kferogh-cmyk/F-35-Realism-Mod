//------------------------------------------------------------------------------------------------
//! Session 2: DCS-style mouse-cursor clickable cockpit (local pilot client only).
//!
//! Uses exact 3D pivot positions exported from Blender into docs/cockpit_hotspots.json
//! (generated into F35R_CockpitHotspots.c) plus the 2.5:1 PCD screen quad corners.
//! Screen-to-world mouse ray comes from WorkspaceWidget.ProjScreenToWorldNative so 1:1
//! clicking matches the visual cockpit from the pilot-eye camera.
//!
//! Cursor mode is activated by `F35_ToggleCockpitCursor` (default LAlt + C) and uses
//! `F35R_CockpitCursorContext` (Priority 30, Flags 0x6 = Overlay | CursorVisible):
//! mouse-look is suspended while HOTAS / keyboard flight contexts remain active.
//! Auto-disables on menu open, pilot exit, ejection, destruction, or third-person view.
//------------------------------------------------------------------------------------------------
class F35R_ClickableCockpit
{
	protected COC_F35_FlightComponent m_Flight;
	protected F35R_SystemsManagerComponent m_Sys;
	protected IEntity m_Owner;

	protected bool m_bCursorMode;
	protected bool m_bPrevToggle;
	protected bool m_bPrevLeft;
	protected bool m_bPrevRight;

	protected int m_iHoverId = -1;
	protected bool m_bPcdHover;
	protected string m_sHoverLabel;
	protected string m_sHoverState;
	protected float m_fHoverAge;
	protected int m_iLaserDigit = 4;

	//------------------------------------------------------------------------------------------------
	void F35R_ClickableCockpit(COC_F35_FlightComponent flight, F35R_SystemsManagerComponent sys)
	{
		m_Flight = flight;
		m_Sys = sys;
		if (!m_Flight || !m_Sys || System.IsConsoleApp())
			return;

		m_Owner = m_Flight.GetOwner();
	}

	//------------------------------------------------------------------------------------------------
	void Destroy()
	{
		if (m_bCursorMode)
			m_bCursorMode = false;

		m_Flight = null;
		m_Sys = null;
		m_Owner = null;
		m_iHoverId = -1;
		m_bPcdHover = false;
		m_sHoverLabel = "";
		m_sHoverState = "";
	}

	bool IsCursorMode() { return m_bCursorMode; }
	bool HasHover() { return m_iHoverId >= 0 || m_bPcdHover; }
	int GetHoverId() { return m_iHoverId; }
	string GetHoverLabel() { return m_sHoverLabel; }
	string GetHoverState() { return m_sHoverState; }

	//------------------------------------------------------------------------------------------------
	protected bool CanUseCursor()
	{
		if (!m_Flight || !m_Sys || !m_Owner || m_Owner.IsDeleted())
			return false;
		if (!m_Flight.IsLocalPilot() || m_Flight.IsDestroyed())
			return false;
		if (m_Flight.F35R_GetEjectSeat())
			return false;

		MenuManager menus = GetGame().GetMenuManager();
		if (menus && menus.IsAnyMenuOpen())
			return false;

		ChimeraCharacter pilot = ChimeraCharacter.Cast(m_Flight.GetActivePilot());
		if (!pilot || !pilot.GetCharacterController() || pilot.GetCharacterController().IsInThirdPersonView())
			return false;

		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Closest approach of ray (o + t*d, t in [0.05..2.2]) to hotspot sphere. Returns hit t or -1.
	protected float RaySphere(vector o, vector d, vector c, float radius)
	{
		vector oc = o - c;
		float b = vector.Dot(oc, d);
		if (b > 0.0)
			return -1.0;

		float c2 = vector.Dot(oc, oc) - radius * radius;
		float disc = b * b - c2;
		if (disc < 0.0)
			return -1.0;

		float t = -b - Math.Sqrt(disc);
		if (t < 0.05)
			t = -b + Math.Sqrt(disc);
		if (t < 0.05 || t > 2.2)
			return -1.0;

		return t;
	}

	//------------------------------------------------------------------------------------------------
	//! Möller-Trumbore ray-triangle intersection against the exact PCD quad corners.
	protected bool RayTri(vector orig, vector dir, vector v0, vector v1, vector v2, out float t, out float b1, out float b2)
	{
		vector e1 = v1 - v0;
		vector e2 = v2 - v0;
		vector q = SCR_Math3D.Cross(dir, e2);
		float a = vector.Dot(e1, q);
		if (Math.AbsFloat(a) < 1e-6)
			return false;

		float f = 1.0 / a;
		vector s = orig - v0;
		b1 = f * vector.Dot(s, q);
		if (b1 < -0.0001 || b1 > 1.0001)
			return false;

		vector q2 = SCR_Math3D.Cross(s, e1);
		b2 = f * vector.Dot(dir, q2);
		if (b2 < -0.0001 || (b1 + b2) > 1.0001)
			return false;

		t = f * vector.Dot(e2, q2);
		return t > 0.05 && t <= 2.2;
	}

	//------------------------------------------------------------------------------------------------
	//! Build the jet-local mouse ray from the active camera through the current cursor pixel.
	protected bool GetMouseRay(out vector oLocal, out vector dLocal)
	{
		oLocal = vector.Zero;
		dLocal = vector.Zero;

		WorkspaceWidget ws = GetGame().GetWorkspace();
		BaseWorld world = GetGame().GetWorld();
		if (!ws || !world)
			return false;

		int mx = 0;
		int my = 0;
		WidgetManager.GetMousePos(mx, my);
		float mxF = mx;
		float myF = my;
		vector dirW = vector.Zero;
		vector origW = ws.ProjScreenToWorldNative(mxF, myF, dirW, world);
		if (dirW.LengthSq() < 0.0001)
			return false;

		oLocal = m_Owner.CoordToLocal(origW);
		dLocal = m_Owner.VectorToLocal(dirW);
		float dLen = dLocal.Length();
		if (dLen < 0.0001)
			return false;

		dLocal = dLocal / dLen;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Find the nearest physical switch hotspot or PCD UV under the cursor.
	protected void UpdateHover()
	{
		m_iHoverId = -1;
		m_bPcdHover = false;
		m_sHoverLabel = "";
		m_sHoverState = "";

		vector o;
		vector d;
		if (!GetMouseRay(o, d))
			return;

		float bestT = 100.0;
		int bestId = -1;
		for (int i = 0; i < F35R_CockpitHotspots.COUNT; i++)
		{
			vector pos = F35R_CockpitHotspots.PosOf(i);
			float rad = F35R_CockpitHotspots.RadiusOf(i);
			float t = RaySphere(o, d, pos, rad);
			if (t >= 0.0 && t < bestT)
			{
				bestT = t;
				bestId = i;
			}
		}

		if (bestId >= 0)
		{
			m_iHoverId = bestId;
			m_sHoverLabel = F35R_CockpitHotspots.LabelOf(bestId);
			m_sHoverState = StateOf(bestId);
			return;
		}

		float tTri = 0;
		float b1 = 0;
		float b2 = 0;
		float u = 0;
		float v = 0;
		bool hit = false;
		if (RayTri(o, d, F35R_CockpitHotspots.PCD_TL, F35R_CockpitHotspots.PCD_TR, F35R_CockpitHotspots.PCD_BR, tTri, b1, b2))
		{
			u = b1 + b2;
			v = b2;
			hit = true;
		}
		else if (RayTri(o, d, F35R_CockpitHotspots.PCD_TL, F35R_CockpitHotspots.PCD_BR, F35R_CockpitHotspots.PCD_BL, tTri, b1, b2))
		{
			u = b1;
			v = b1 + b2;
			hit = true;
		}

		if (!hit || u < 0.0 || u > 1.0 || v < 0.0 || v > 1.0)
			return;

		COC_F35_PCD pcd = m_Sys.GetLocalPcd();
		if (pcd)
		{
			pcd.SetCursorUV(u, v);
			if (pcd.HasHoveredHotspot())
			{
				m_bPcdHover = true;
				m_sHoverLabel = pcd.GetHoveredLabel();
				m_sHoverState = "TAP";
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Per-frame local update driven by F35R_SystemsManagerComponent.EOnFrame.
	void Update(float dt)
	{
		if (!m_Flight || !m_Sys || !m_Owner || System.IsConsoleApp())
			return;

		InputManager im = GetGame().GetInputManager();
		if (im)
		{
			im.ActivateContext("F35R_DebugContext");
			float toggleVal = im.GetActionValue("F35_ToggleCockpitCursor");
			bool toggleDown = toggleVal > 0.5;
			if (toggleDown && !m_bPrevToggle && CanUseCursor())
				m_bCursorMode = !m_bCursorMode;

			m_bPrevToggle = toggleDown;
		}

		if (!CanUseCursor())
		{
			if (m_bCursorMode)
			{
				m_bCursorMode = false;
				COC_F35_PCD pcdOff = m_Sys.GetLocalPcd();
				if (pcdOff)
					pcdOff.SetCursorUV(-1.0, -1.0);
			}

			m_iHoverId = -1;
			m_bPcdHover = false;
			m_sHoverLabel = "";
			m_sHoverState = "";
			m_fHoverAge = 0;
			return;
		}

		if (m_bCursorMode && im)
			im.ActivateContext("F35R_CockpitCursorContext");

		m_fHoverAge += dt;
		if (m_bCursorMode)
			UpdateHover();
		else
		{
			m_iHoverId = -1;
			m_bPcdHover = false;
			m_sHoverLabel = "";
			m_sHoverState = "";
		}

		if (!m_bCursorMode || !im)
			return;

		bool left = im.GetActionValue("F35R_MouseLeft") > 0.5;
		bool right = im.GetActionValue("F35R_MouseRight") > 0.5;
		float wheel = im.GetActionValue("F35R_MouseWheel");

		if (left && !m_bPrevLeft)
			DispatchClick(false);
		if (right && !m_bPrevRight)
			DispatchClick(true);
		if (Math.AbsFloat(wheel) > 0.01)
			DispatchWheel(wheel);

		m_bPrevLeft = left;
		m_bPrevRight = right;
	}

	//------------------------------------------------------------------------------------------------
	protected void DispatchClick(bool secondary)
	{
		if (m_iHoverId >= 0)
		{
			int act = F35R_CockpitHotspots.ActionOf(m_iHoverId);
			int param = F35R_CockpitHotspots.ParamOf(m_iHoverId);
			if (act == F35R_CockpitHotspots.ACT_FLIGHT_FLAG)
			{
				bool on = m_Flight.HasFlag(param);
				if (on != !secondary)
					m_Flight.RequestToggle(param);
			}
			else if (act == F35R_CockpitHotspots.ACT_FLIGHT_EJECT)
			{
				m_Flight.RequestEject();
			}
			else if (act == F35R_CockpitHotspots.ACT_RIGHT_SWITCH)
			{
				F35R_RightCockpitPanel rp = m_Sys.GetRightPanel();
				if (rp)
					rp.ActivateSwitchDir(F35R_CockpitHotspots.RightIndex(m_iHoverId), !secondary);
			}
			else if (act == F35R_CockpitHotspots.ACT_SYS_FLAG)
			{
				if (m_Sys.HasSysFlag(param) != !secondary)
					m_Sys.RequestSetSysFlag(param, !secondary);
			}
			else if (act == F35R_CockpitHotspots.ACT_ROTARY)
			{
				if (secondary && param == 4)
				{
					// RMB on TACAN rotary toggles X/Y band
					m_Sys.RequestAdjustTacan(0, true);
					return;
				}
				if (secondary && param == 6)
				{
					// RMB on LASER rotary selects the digit the wheel / LMB steps (4 -> 3 -> 2 -> 4)
					m_iLaserDigit = m_iLaserDigit - 1;
					if (m_iLaserDigit < 2)
						m_iLaserDigit = 4;
					return;
				}

				float rotStep = 1.0;
				if (secondary)
					rotStep = -1.0;

				DispatchWheel(rotStep);
			}
			return;
		}

		if (m_bPcdHover)
		{
			vector o;
			vector d;
			if (GetMouseRay(o, d))
			{
				float t = 0;
				float b1 = 0;
				float b2 = 0;
				float u = 0;
				float v = 0;
				if (RayTri(o, d, F35R_CockpitHotspots.PCD_TL, F35R_CockpitHotspots.PCD_TR, F35R_CockpitHotspots.PCD_BR, t, b1, b2))
				{
					u = b1 + b2;
					v = b2;
				}
				else if (RayTri(o, d, F35R_CockpitHotspots.PCD_TL, F35R_CockpitHotspots.PCD_BR, F35R_CockpitHotspots.PCD_BL, t, b1, b2))
				{
					u = b1;
					v = b1 + b2;
				}
				else
					return;

				COC_F35_PCD pcd = m_Sys.GetLocalPcd();
				if (pcd)
					pcd.TriggerTouchAt(Math.Clamp(u, 0.0, 1.0), Math.Clamp(v, 0.0, 1.0), secondary);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Mouse wheel / rotary selector stepping (brightness, backlight, volume, TACAN, laser, bingo).
	protected void DispatchWheel(float delta)
	{
		int step = 1;
		if (delta < 0.0)
			step = -1;
		if (delta == 0.0)
			step = 0;

		int rotary = 0;
		if (m_iHoverId >= 0 && F35R_CockpitHotspots.ActionOf(m_iHoverId) == F35R_CockpitHotspots.ACT_ROTARY)
			rotary = F35R_CockpitHotspots.ParamOf(m_iHoverId);
		else
			rotary = 1; // default wheel adjusts PCD brightness

		COC_F35_PCD pcd = m_Sys.GetLocalPcd();
		switch (rotary)
		{
			case 1:
				if (pcd && step != 0)
					pcd.StepBrightnessMode(step);
				break;
			case 2:
				if (step != 0)
					m_Sys.StepPanelBacklight(step);
				break;
			case 3:
				if (step != 0)
					FWS_Volume.Set(Math.Clamp(FWS_Volume.Get() + step * 0.1, 0.0, 1.0));
				break;
			case 4:
				m_Sys.RequestAdjustTacan(step, false);
				break;
			case 5:
				m_Sys.RequestAdjustTacan(step, true);
				break;
			case 6:
				if (step != 0)
					m_Sys.RequestStepLaserDigit(m_iLaserDigit);
				break;
			case 7:
				m_Sys.RequestAdjustBingo(step);
				break;
			case 8:
				m_Sys.RequestCycleSteerpoint(step);
				break;
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Compact DCS-style hover readout `[Control Name] — [Current State]`.
	string StateOf(int id)
	{
		int act = F35R_CockpitHotspots.ActionOf(id);
		int param = F35R_CockpitHotspots.ParamOf(id);
		if (act == F35R_CockpitHotspots.ACT_FLIGHT_FLAG)
		{
			if (m_Flight.HasFlag(param))
				return "ON";
			return "OFF";
		}
		if (act == F35R_CockpitHotspots.ACT_SYS_FLAG)
		{
			if (m_Sys.HasSysFlag(param))
				return "ON";
			return "OFF";
		}
		if (act == F35R_CockpitHotspots.ACT_RIGHT_SWITCH)
		{
			F35R_RightCockpitPanel rp = m_Sys.GetRightPanel();
			if (rp)
				return rp.GetSwitchLabel(F35R_CockpitHotspots.RightIndex(id));
		}
		if (act == F35R_CockpitHotspots.ACT_ROTARY)
		{
			COC_F35_PCD pcdTip = m_Sys.GetLocalPcd();
			if (param == 1)
			{
				if (pcdTip)
					return pcdTip.GetBrightnessName();
				return "DAY";
			}
			if (param == 2)
				return m_Sys.GetPanelBacklightName();
			if (param == 3)
				return string.Format("%1%%", Math.Round(FWS_Volume.Get() * 100.0));
			if (param == 4)
				return m_Sys.GetTacanString();
			if (param == 6)
				return string.Format("%1 (DIGIT %2)", m_Sys.GetLaserCode(), m_iLaserDigit);
			return "WHEEL";
		}
		if (act == F35R_CockpitHotspots.ACT_FLIGHT_EJECT)
			return "PULL";
		return "TAP";
	}
}
