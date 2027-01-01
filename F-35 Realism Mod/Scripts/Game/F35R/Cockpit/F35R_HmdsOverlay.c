//------------------------------------------------------------------------------------------------
//! Standalone DCS-level Gen III HMDS virtual HUD (vHUD) overlay driven directly by F35_EFM.
//! Layout-backed (`F35R_HMDS_Overlay.layout`) with zero per-frame heap allocations:
//!   - All widgets are resolved once via FindAnyWidget() in Init().
//!   - Conformal CanvasWidget symbology (pitch ladder, FPM, AoA E-bracket, heading tape,
//!     bank arc, STOVL hover drift velocity vector) uses pre-allocated draw command pools.
//!   - Zero dependency on Driftusy's legacy COC_F35_HMD.
//------------------------------------------------------------------------------------------------
class F35R_HmdsOverlay
{
	static const ResourceName LAYOUT_PATH = "{6B3B3C9200F35AD4}UI/layouts/F35R/F35R_HMDS_Overlay.layout";
	static const int LINE_POOL = 96;
	static const int TEXT_POOL = 24;
	static const int C_GREEN = 0xEE38F57A;
	static const int C_CYAN = 0xEE3DE0FF;
	static const int C_AMBER = 0xEEFFB424;
	static const int C_RED = 0xEEFF3434;

	protected IEntity m_Owner;
	protected F35EFM_ControllerComponent m_Efm;
	protected F35R_SystemsManagerComponent m_Sys;
	protected F35R_ElectricalBusComponent m_Bus;
	protected F35R_ClickableCockpit m_Click;

	protected Widget m_wRoot;
	protected CanvasWidget m_wCanvas;
	protected Widget m_wSpeedBox;
	protected TextWidget m_wCas;
	protected TextWidget m_wMach;
	protected Widget m_wAltBox;
	protected TextWidget m_wBaroAlt;
	protected TextWidget m_wRadAlt;
	protected TextWidget m_wVvi;
	protected TextWidget m_wHeading;
	protected TextWidget m_wAlpha;
	protected TextWidget m_wGLoad;
	protected TextWidget m_wModeFlap;
	protected TextWidget m_wGearHook;
	protected TextWidget m_wStovlCue;
	protected TextWidget m_wWeaponArm;
	protected PanelWidget m_wAlertBanner;
	protected TextWidget m_wAlertText;
	protected TextWidget m_wCursorBadge;
	protected PanelWidget m_wTooltipBox;
	protected TextWidget m_wTooltipText;

	// Pre-allocated zero-allocation CanvasWidget draw command pools
	protected ref array<ref CanvasWidgetCommand> m_aCmds = {};
	protected ref array<ref LineDrawCommand> m_aLines = {};
	protected ref array<ref TextDrawCommand> m_aTexts = {};
	protected int m_iLineUsed;
	protected int m_iTextUsed;
	protected bool m_bBuilt;
	protected float m_fBlink;
	protected int m_iDeclutterMode;
	protected bool m_bDebugTelemetry;

	//------------------------------------------------------------------------------------------------
	void F35R_HmdsOverlay(IEntity owner, F35EFM_ControllerComponent efm, F35R_SystemsManagerComponent sys, F35R_ElectricalBusComponent bus)
	{
		m_Owner = owner;
		m_Efm = efm;
		m_Sys = sys;
		m_Bus = bus;
		if (!System.IsConsoleApp())
			BuildOverlay();
	}

	void SetClickable(F35R_ClickableCockpit click)
	{
		m_Click = click;
	}

	void CycleDeclutter()
	{
		m_iDeclutterMode = (m_iDeclutterMode + 1) % 3;
	}

	void ToggleDebugTelemetry()
	{
		m_bDebugTelemetry = !m_bDebugTelemetry;
	}

	bool IsDebugTelemetry()
	{
		return m_bDebugTelemetry;
	}

	//------------------------------------------------------------------------------------------------
	protected void BuildOverlay()
	{
		if (m_bBuilt || System.IsConsoleApp())
			return;
		WorkspaceWidget ws = GetGame().GetWorkspace();
		if (!ws)
			return;

		m_wRoot = ws.CreateWidgets(LAYOUT_PATH);
		if (!m_wRoot)
			return;

		Widget rootNamed = m_wRoot.FindAnyWidget("HMDS_Root");
		if (rootNamed)
			m_wRoot = rootNamed;

		m_wCanvas = CanvasWidget.Cast(m_wRoot.FindAnyWidget("HMDS_Canvas"));
		m_wSpeedBox = m_wRoot.FindAnyWidget("HMDS_SpeedBox");
		m_wCas = TextWidget.Cast(m_wRoot.FindAnyWidget("HMDS_CasValue"));
		m_wMach = TextWidget.Cast(m_wRoot.FindAnyWidget("HMDS_MachValue"));
		m_wAltBox = m_wRoot.FindAnyWidget("HMDS_AltBox");
		m_wBaroAlt = TextWidget.Cast(m_wRoot.FindAnyWidget("HMDS_BaroAltValue"));
		m_wRadAlt = TextWidget.Cast(m_wRoot.FindAnyWidget("HMDS_RadAltValue"));
		m_wVvi = TextWidget.Cast(m_wRoot.FindAnyWidget("HMDS_VviValue"));
		m_wHeading = TextWidget.Cast(m_wRoot.FindAnyWidget("HMDS_HeadingValue"));
		m_wAlpha = TextWidget.Cast(m_wRoot.FindAnyWidget("HMDS_AlphaValue"));
		m_wGLoad = TextWidget.Cast(m_wRoot.FindAnyWidget("HMDS_GLoadValue"));
		m_wModeFlap = TextWidget.Cast(m_wRoot.FindAnyWidget("HMDS_ModeFlapValue"));
		m_wGearHook = TextWidget.Cast(m_wRoot.FindAnyWidget("HMDS_GearHookValue"));
		m_wStovlCue = TextWidget.Cast(m_wRoot.FindAnyWidget("HMDS_StovlCueValue"));
		m_wWeaponArm = TextWidget.Cast(m_wRoot.FindAnyWidget("HMDS_WeaponArmValue"));
		m_wAlertBanner = PanelWidget.Cast(m_wRoot.FindAnyWidget("HMDS_MasterAlertBanner"));
		m_wAlertText = TextWidget.Cast(m_wRoot.FindAnyWidget("HMDS_MasterAlertText"));
		m_wCursorBadge = TextWidget.Cast(m_wRoot.FindAnyWidget("HMDS_CursorModeBadge"));
		m_wTooltipBox = PanelWidget.Cast(m_wRoot.FindAnyWidget("HMDS_TooltipBox"));
		m_wTooltipText = TextWidget.Cast(m_wRoot.FindAnyWidget("HMDS_TooltipText"));

		// Pre-allocate draw command pools once (ZERO heap allocations during Update)
		for (int i = 0; i < LINE_POOL; i++)
		{
			LineDrawCommand lc = new LineDrawCommand();
			lc.m_iColor = 0;
			lc.m_fWidth = 2.0;
			lc.m_Vertices = new array<float>();
			lc.m_Vertices.Insert(0.0);
			lc.m_Vertices.Insert(0.0);
			lc.m_Vertices.Insert(0.0);
			lc.m_Vertices.Insert(0.0);
			m_aLines.Insert(lc);
			m_aCmds.Insert(lc);
		}
		for (int j = 0; j < TEXT_POOL; j++)
		{
			TextDrawCommand tc = new TextDrawCommand();
			tc.m_iColor = 0;
			tc.m_sText = "";
			tc.m_fSize = 14.0;
			m_aTexts.Insert(tc);
			m_aCmds.Insert(tc);
		}

		if (m_wCanvas)
			m_wCanvas.SetDrawCommands(m_aCmds);

		m_wRoot.SetVisible(false);
		m_bBuilt = true;
	}

	//------------------------------------------------------------------------------------------------
	void Destroy()
	{
		if (m_wRoot)
			m_wRoot.RemoveFromHierarchy();
		m_wRoot = null;
		m_wCanvas = null;
		m_aCmds.Clear();
		m_aLines.Clear();
		m_aTexts.Clear();
		m_bBuilt = false;
	}

	//------------------------------------------------------------------------------------------------
	protected void BeginCanvas()
	{
		m_iLineUsed = 0;
		m_iTextUsed = 0;
	}

	protected void DrawLine(float x0, float y0, float x1, float y1, int col, float width = 2.0)
	{
		if (m_iLineUsed >= LINE_POOL)
			return;
		LineDrawCommand lc = m_aLines[m_iLineUsed];
		lc.m_Vertices[0] = x0;
		lc.m_Vertices[1] = y0;
		lc.m_Vertices[2] = x1;
		lc.m_Vertices[3] = y1;
		lc.m_iColor = col;
		lc.m_fWidth = width;
		m_iLineUsed++;
	}

	protected void DrawText(float x, float y, string txt, int col, float size = 14.0)
	{
		if (m_iTextUsed >= TEXT_POOL)
			return;
		TextDrawCommand tc = m_aTexts[m_iTextUsed];
		tc.m_Position = Vector(x, y, 0.0);
		tc.m_sText = txt;
		tc.m_iColor = col;
		tc.m_fSize = size;
		m_iTextUsed++;
	}

	protected void EndCanvas()
	{
		for (int i = m_iLineUsed; i < LINE_POOL; i++)
			m_aLines[i].m_iColor = 0;
		for (int j = m_iTextUsed; j < TEXT_POOL; j++)
		{
			m_aTexts[j].m_iColor = 0;
			m_aTexts[j].m_sText = "";
		}
		if (m_wCanvas)
			m_wCanvas.SetDrawCommands(m_aCmds);
	}

	//------------------------------------------------------------------------------------------------
	void Update(float dt)
	{
		if (!m_bBuilt || !m_wRoot || !m_Efm || !m_Sys || System.IsConsoleApp())
			return;

		bool localPilot = m_Efm.IsLocalPlayerPilot();
		bool powered = m_Bus && m_Bus.IsBootComplete();
		bool show = localPilot && powered && !IsThirdPerson();
		m_wRoot.SetVisible(show);
		if (!show)
			return;

		F35EFM_TelemetryState tel = m_Efm.GetTelemetry();
		if (!tel)
			return;

		m_fBlink += dt;
		bool blinkOn = Math.Mod(m_fBlink, 0.5) < 0.25;

		// Check Alt+H declutter hotkey
		InputManager im = GetGame().GetInputManager();
		if (im && im.GetActionValue("F35R_CycleHmdMode") > 0.5)
			CycleDeclutter();

		float casKt = tel.m_fCASMs * 1.943844;
		float altFt = tel.m_fAltitudeMSLM * 3.28084;
		float raltFt = tel.m_fAltitudeAGLM * 3.28084;
		float vviFpm = tel.m_fVelWorldY * 196.8504;
		float hdgDeg = tel.m_fHeadingDeg;
		if (hdgDeg < 0.0)
			hdgDeg += 360.0;

		if (m_wCas)
			m_wCas.SetText(Math.Round(casKt).ToString());
		if (m_wMach)
			m_wMach.SetText("M " + tel.m_fMach.ToString(4, 2));
		if (m_wBaroAlt)
			m_wBaroAlt.SetText(Math.Round(altFt).ToString());
		if (m_wRadAlt)
		{
			if (raltFt < 5000.0)
				m_wRadAlt.SetText("R " + Math.Round(raltFt).ToString());
			else
				m_wRadAlt.SetText("");
		}
		if (m_wVvi)
			m_wVvi.SetText("VV " + Math.Round(vviFpm).ToString());
		if (m_wHeading)
			m_wHeading.SetText(Math.Round(hdgDeg).ToString());
		if (m_wAlpha)
			m_wAlpha.SetText("AOA " + tel.m_fAlphaDeg.ToString(4, 1));
		if (m_wGLoad)
			m_wGLoad.SetText(tel.m_fNz.ToString(3, 1) + " G");

		if (m_wModeFlap)
		{
			string modeStr = "CTOL NORM";
			if (tel.m_iClawMode == 1)
				modeStr = "PA APPR";
			else if (tel.m_iClawMode == 2)
				modeStr = "STOVL UCL";
			else if (tel.m_iClawMode == 3)
				modeStr = "DIRECT";
			m_wModeFlap.SetText(modeStr);
		}

		if (m_wGearHook)
		{
			string gStr = "GEAR UP";
			if (tel.m_fGearAnim01 >= 0.98)
				gStr = "3 GREEN";
			else if (tel.m_fGearAnim01 > 0.02)
				gStr = "GEAR TRNS";
			if (m_Efm.IsParkingBrakeOn() && tel.m_bWeightOnWheels)
				gStr = gStr + " BRK";
			m_wGearHook.SetText(gStr);
		}

		if (m_wStovlCue)
		{
			string fanStr = "OFF";
			if (tel.m_fLiftFanDoor01 > 0.15)
				fanStr = Math.Round(tel.m_fLiftFanThrustN * 0.001).ToString() + "kN";
			m_wStovlCue.SetText("NOZ " + Math.Round(tel.m_fNozzleDeg).ToString() + "  FAN " + fanStr);
		}

		if (m_wWeaponArm)
		{
			if (m_Sys.IsMasterArmOn())
			{
				m_wWeaponArm.SetText("MASTER ARM");
				m_wWeaponArm.SetColorInt(C_RED);
			}
			else
			{
				m_wWeaponArm.SetText("SAFE");
				m_wWeaponArm.SetColorInt(C_GREEN);
			}
		}

		// Master Caution / Warning flashing banner
		if (m_wAlertBanner && m_wAlertText)
		{
			bool hasWarn = m_Sys.HasMasterWarning();
			bool hasCaut = m_Sys.HasUnackedCaution();
			if (hasWarn && blinkOn)
			{
				m_wAlertBanner.SetVisible(true);
				m_wAlertBanner.SetColorInt(0xD8D02018);
				m_wAlertText.SetText(m_Sys.GetPrimaryAlertText());
			}
			else if (hasCaut && blinkOn)
			{
				m_wAlertBanner.SetVisible(true);
				m_wAlertBanner.SetColorInt(0xD8C88210);
				m_wAlertText.SetText(m_Sys.GetPrimaryAlertText());
			}
			else
			{
				m_wAlertBanner.SetVisible(false);
			}
		}

		// Interactive cursor badge & hover tooltip
		bool curOn = m_Click && m_Click.IsCursorMode();
		if (m_wCursorBadge)
			m_wCursorBadge.SetVisible(curOn);
		if (m_wTooltipBox && m_wTooltipText)
		{
			string tip = "";
			if (curOn && m_Click)
				tip = m_Click.GetHoverTooltip();
			bool showTip = tip != "";
			m_wTooltipBox.SetVisible(showTip);
			if (showTip)
				m_wTooltipText.SetText(tip);
		}

		// Conformal CanvasWidget symbology
		DrawSymbology(tel, casKt, hdgDeg);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawSymbology(F35EFM_TelemetryState tel, float casKt, float hdgDeg)
	{
		if (!m_wCanvas)
			return;

		float w = 1920.0;
		float h = 1080.0;
		WorkspaceWidget ws = GetGame().GetWorkspace();
		if (ws)
		{
			float sw;
			float sh;
			ws.GetScreenSize(sw, sh);
			if (sw > 100 && sh > 100)
			{
				w = sw;
				h = sh;
			}
		}

		float cx = w * 0.5;
		float cy = h * 0.5;
		float pxPerDeg = h * 0.015;

		BeginCanvas();

		// 1. Watermark boresight cross
		DrawLine(cx - 12.0, cy, cx - 4.0, cy, C_GREEN, 2.0);
		DrawLine(cx + 4.0, cy, cx + 12.0, cy, C_GREEN, 2.0);
		DrawLine(cx, cy - 10.0, cx, cy - 3.0, C_GREEN, 2.0);

		// 2. Roll-stabilized pitch ladder & horizon line
		float bankRad = tel.m_fRollDeg * Math.DEG2RAD;
		float cosB = Math.Cos(bankRad);
		float sinB = Math.Sin(bankRad);

		float pitchOff = tel.m_fPitchDeg * pxPerDeg;
		float hLen = 190.0;
		DrawRotLine(cx, cy, cosB, sinB, -hLen, pitchOff, -42.0, pitchOff, C_GREEN, 2.5);
		DrawRotLine(cx, cy, cosB, sinB, 42.0, pitchOff, hLen, pitchOff, C_GREEN, 2.5);

		if (m_iDeclutterMode < 2)
		{
			for (int rung = -30; rung <= 30; rung += 5)
			{
				if (rung == 0)
					continue;
				float ry = (tel.m_fPitchDeg - rung) * pxPerDeg;
				if (Math.AbsFloat(ry) > h * 0.30)
					continue;
				float rLen = 78.0;
				float tick = 12.0;
				if (rung < 0)
					tick = -12.0;
				// Left & right ladder bars
				DrawRotLine(cx, cy, cosB, sinB, -rLen, ry, -34.0, ry, C_GREEN, 1.8);
				DrawRotLine(cx, cy, cosB, sinB, -rLen, ry, -rLen, ry + tick, C_GREEN, 1.8);
				DrawRotLine(cx, cy, cosB, sinB, 34.0, ry, rLen, ry, C_GREEN, 1.8);
				DrawRotLine(cx, cy, cosB, sinB, rLen, ry, rLen, ry + tick, C_GREEN, 1.8);
			}
		}

		// 3. Flight Path Marker (FPM) or STOVL Hover Drift Velocity Vector
		bool stovlHover = tel.m_fNozzleDeg > 30.0 || (m_Efm.IsStovlModeCmd() && casKt < 65.0);
		if (stovlHover)
		{
			// Hover velocity cross + drift vector (scaled 1 kt -> 6 px)
			float fwdKt = tel.m_fVelBodyZ * 1.943844;
			float rightKt = tel.m_fVelBodyX * 1.943844;
			float vx = Math.Clamp(rightKt * 6.0, -140.0, 140.0);
			float vy = Math.Clamp(-fwdKt * 6.0, -140.0, 140.0);
			DrawLine(cx - 10.0, cy, cx + 10.0, cy, C_CYAN, 2.0);
			DrawLine(cx, cy - 10.0, cx, cy + 10.0, C_CYAN, 2.0);
			DrawLine(cx, cy, cx + vx, cy + vy, C_CYAN, 2.5);
			DrawLine(cx + vx - 6.0, cy + vy - 6.0, cx + vx + 6.0, cy + vy + 6.0, C_CYAN, 2.0);
			DrawLine(cx + vx - 6.0, cy + vy + 6.0, cx + vx + 6.0, cy + vy - 6.0, C_CYAN, 2.0);
			DrawText(cx + 120.0, cy + 115.0, "STOVL HVR", C_CYAN, 15.0);
		}
		else
		{
			float fpmX = cx + Math.Clamp(tel.m_fBetaDeg * pxPerDeg, -180.0, 180.0);
			float fpmY = cy + Math.Clamp(tel.m_fAlphaDeg * pxPerDeg * 0.6, -180.0, 180.0);
			// FPM circle (octagonal) + wings + top fin
			DrawLine(fpmX - 8.0, fpmY, fpmX - 24.0, fpmY, C_GREEN, 2.2);
			DrawLine(fpmX + 8.0, fpmY, fpmX + 24.0, fpmY, C_GREEN, 2.2);
			DrawLine(fpmX, fpmY - 8.0, fpmX, fpmY - 18.0, C_GREEN, 2.2);
			DrawLine(fpmX - 8.0, fpmY, fpmX - 5.0, fpmY - 6.0, C_GREEN, 2.0);
			DrawLine(fpmX - 5.0, fpmY - 6.0, fpmX + 5.0, fpmY - 6.0, C_GREEN, 2.0);
			DrawLine(fpmX + 5.0, fpmY - 6.0, fpmX + 8.0, fpmY, C_GREEN, 2.0);
			DrawLine(fpmX + 8.0, fpmY, fpmX + 5.0, fpmY + 6.0, C_GREEN, 2.0);
			DrawLine(fpmX + 5.0, fpmY + 6.0, fpmX - 5.0, fpmY + 6.0, C_GREEN, 2.0);
			DrawLine(fpmX - 5.0, fpmY + 6.0, fpmX - 8.0, fpmY, C_GREEN, 2.0);

			// PA On-Speed AoA E-Bracket when landing gear is down (target 8.5 deg AoA)
			if (tel.m_fGearAnim01 > 0.5 && !tel.m_bWeightOnWheels)
			{
				float errPx = Math.Clamp((tel.m_fAlphaDeg - 8.5) * pxPerDeg * 0.7, -80.0, 80.0);
				float ex = fpmX - 42.0;
				float ey = fpmY + errPx;
				DrawLine(ex, ey - 18.0, ex, ey + 18.0, C_AMBER, 2.2);
				DrawLine(ex, ey - 18.0, ex + 10.0, ey - 18.0, C_AMBER, 2.2);
				DrawLine(ex, ey, ex + 8.0, ey, C_AMBER, 2.2);
				DrawLine(ex, ey + 18.0, ex + 10.0, ey + 18.0, C_AMBER, 2.2);
			}
		}

		// 4. Conformal Heading Tape
		float tapeY = h * 0.175;
		DrawLine(cx - 180.0, tapeY, cx + 180.0, tapeY, C_GREEN, 1.8);
		DrawLine(cx, tapeY, cx - 6.0, tapeY + 10.0, C_GREEN, 2.0);
		DrawLine(cx, tapeY, cx + 6.0, tapeY + 10.0, C_GREEN, 2.0);
		int baseHdg = Math.Floor(hdgDeg / 5.0) * 5;
		for (int dh = -25; dh <= 25; dh += 5)
		{
			float mark = baseHdg + dh;
			float diff = mark - hdgDeg;
			float tx = cx + diff * 6.5;
			if (Math.AbsFloat(tx - cx) > 175.0)
				continue;
			float tH = 6.0;
			if (Math.Mod(Math.AbsFloat(mark), 10.0) < 0.1)
				tH = 12.0;
			DrawLine(tx, tapeY, tx, tapeY - tH, C_GREEN, 1.8);
		}

		// 5. DCS-style software cockpit cursor reticle (guaranteed visible even if OS cursor is hidden)
		if (m_Click && m_Click.IsCursorMode())
		{
			int mx;
			int my;
			WidgetManager.GetMousePos(mx, my);
			int curCol = C_CYAN;
			if (m_Click.IsHoveringInteractable())
				curCol = C_GREEN;
			float fx = mx;
			float fy = my;
			DrawLine(fx - 12.0, fy, fx - 4.0, fy, curCol, 2.2);
			DrawLine(fx + 4.0, fy, fx + 12.0, fy, curCol, 2.2);
			DrawLine(fx, fy - 12.0, fx, fy - 4.0, curCol, 2.2);
			DrawLine(fx, fy + 4.0, fx, fy + 12.0, curCol, 2.2);
		}

		EndCanvas();
	}

	protected void DrawRotLine(float cx, float cy, float cosB, float sinB, float lx0, float ly0, float lx1, float ly1, int col, float width)
	{
		float x0 = cx + lx0 * cosB - ly0 * sinB;
		float y0 = cy + lx0 * sinB + ly0 * cosB;
		float x1 = cx + lx1 * cosB - ly1 * sinB;
		float y1 = cy + lx1 * sinB + ly1 * cosB;
		DrawLine(x0, y0, x1, y1, col, width);
	}

	protected bool IsThirdPerson()
	{
		if (!m_Efm)
			return false;
		ChimeraCharacter ch = ChimeraCharacter.Cast(m_Efm.GetPilotEntity());
		if (!ch || !ch.GetCharacterController())
			return false;
		return ch.GetCharacterController().IsInThirdPersonView();
	}
}
