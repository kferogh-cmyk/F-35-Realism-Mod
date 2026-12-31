//------------------------------------------------------------------------------------------------
//! Lightweight clickable hotspot record on the 20x8" F-35B PCD touchscreen (`1600 x 624` px).
//------------------------------------------------------------------------------------------------
class F35R_PcdHotspot
{
	float x0;
	float y0;
	float x1;
	float y1;
	int actionId;
	int param;
	string label;

	void F35R_PcdHotspot(float ax0, float ay0, float ax1, float ay1, int act, int p, string lbl)
	{
		x0 = ax0;
		y0 = ay0;
		x1 = ax1;
		y1 = ay1;
		actionId = act;
		param = p;
		label = lbl;
	}

	bool Contains(float x, float y)
	{
		return x >= x0 && x <= x1 && y >= y0 && y <= y1;
	}
}

//------------------------------------------------------------------------------------------------
//! Interactive modular DCS-style Panoramic Cockpit Display (PCD) touchscreen.
//!
//! Features:
//!  - 3 panoramic layout modes (`4P` quad split, `2H` dual half split, `WIDE` 65% TSD + 2 tiles)
//!  - 3 lighting themes (`DAY`, `NGT`, `NVG`) with zero per-frame allocations
//!  - Power-bus gating (`OFF` dark glass, `BATT`/`IPP` boot + readiness, `MAIN_GEN` operational)
//!  - Live chin EOTS thermal RenderTarget cutout aligned across all layout modes
//!  - Tactile hover + pressed-state flash feedback + high-G action fallback API
//!
//! Vanilla Driftusy jets (`F35R_GetSystems() == null`) bypass directly to `super.Update(...)`.
//------------------------------------------------------------------------------------------------
modded class COC_F35_PCD
{
	// PCD quad corners in jet model space (identical to BuildScreen)
	static const vector P_TL = "-0.271 2.9734 6.7850";
	static const vector P_TR = "0.268 2.9764 6.7850";
	static const vector P_BR = "0.278 2.7604 6.7590";
	static const vector P_BL = "-0.279 2.7604 6.7590";

	// Portal page IDs
	static const int PG_TSD = 0;
	static const int PG_ENG = 1;
	static const int PG_SYS = 2;
	static const int PG_SMS = 3;
	static const int PG_NAV = 4;
	static const int PG_EOTS = 5;
	static const int PG_EFI = 6;
	static const int PG_BIT = 7;

	// Modular panoramic layout modes
	static const int LAYOUT_QUAD = 0;
	static const int LAYOUT_DUAL = 1;
	static const int LAYOUT_WIDE = 2;

	// Brightness / lighting themes
	static const int BRIGHT_DAY = 0;
	static const int BRIGHT_NGT = 1;
	static const int BRIGHT_NVG = 2;

	// Hotspot action IDs
	static const int ACT_SET_PORTAL = 1;
	static const int ACT_RANGE_DELTA = 2;
	static const int ACT_TOGGLE_SYS = 3;
	static const int ACT_MASTER_ARM = 4;
	static const int ACT_TOGGLE_BAYS = 5;
	static const int ACT_NEXT_WPN = 6;
	static const int ACT_ACK_CAUT = 7;
	static const int ACT_BIG_VIEW = 8;
	static const int ACT_BINGO_DELTA = 9;
	static const int ACT_LASER_STEP = 10;
	static const int ACT_TACAN_CH = 11;
	static const int ACT_TACAN_BAND = 12;
	static const int ACT_WPT_DELTA = 13;
	static const int ACT_EOTS_PALETTE = 14;
	static const int ACT_NEXT_LOADOUT = 15;
	static const int ACT_CYCLE_TANKS = 16;
	static const int ACT_JETT_TANKS = 17;
	static const int ACT_EOTS_ZOOM = 18;
	static const int ACT_EOTS_STAB = 19;
	static const int ACT_CYCLE_LAYOUT = 20;
	static const int ACT_CYCLE_BRIGHT = 21;

	static const int EOTS_CAM_INDEX = 27;

	protected int m_aPortalPage[4];
	protected bool m_bPortalsInit;
	protected int m_iLayoutMode;
	protected int m_iBrightMode;

	// Cached active theme palette (updated when drawing, zero allocations)
	protected int m_iColBg = 0xFF04080B;
	protected int m_iColBar = 0xFF081218;
	protected int m_iColFrame = 0xFF2C4C58;
	protected int m_iColLabel = 0xFF38D8F2;
	protected int m_iColText = 0xFFE8F2F0;
	protected int m_iColAccent = 0xFF48E8FF;
	protected int m_iColGood = 0xFF30F25C;
	protected int m_iColWarn = 0xFFFFB424;
	protected int m_iColCrit = 0xFFFF3434;
	protected int m_iColDim = 0xFF56686E;
	protected int m_iColBtnBg = 0xFF0E1D26;
	protected int m_iColBtnAct = 0xFF143442;
	protected int m_iColTabBg = 0xFF0A141A;

	protected ref array<ref F35R_PcdHotspot> m_aHotspots = {};
	protected bool m_bCursorValid;
	protected float m_fCursorX;
	protected float m_fCursorY;
	protected int m_iHoveredIdx = -1;
	protected bool m_bRegisteredSys;

	// Tactile tap-flash feedback state
	protected float m_fPressFlashT;
	protected int m_iLastActId;
	protected int m_iLastActParam;

	// Live EOTS thermal camera & RenderTarget feed widgets (local pilot only)
	protected ScriptCamera m_EotsCam;
	protected RenderTargetWidget m_wEotsFeed;
	protected RenderTargetWidget m_wBigEotsFeed;
	protected int m_iAppliedEotsPal = -1;
	protected float m_fAppliedEotsFov = -1.0;
	protected bool m_bEotsFeedVisible;
	protected float m_fEotsVx0;
	protected float m_fEotsVy0;
	protected float m_fEotsVx1;
	protected float m_fEotsVy1;

	//------------------------------------------------------------------------------------------------
	protected void ApplyTheme()
	{
		if (m_iBrightMode == BRIGHT_NGT)
		{
			m_iColBg = 0xFF020406;
			m_iColBar = 0xFF050A0E;
			m_iColFrame = 0xFF1D333C;
			m_iColLabel = 0xFF2896AA;
			m_iColText = 0xFFA2B6B4;
			m_iColAccent = 0xFF2FB4CC;
			m_iColGood = 0xFF22A644;
			m_iColWarn = 0xFFCC8C1E;
			m_iColCrit = 0xFFCC2C2C;
			m_iColDim = 0xFF3E4C52;
			m_iColBtnBg = 0xFF091218;
			m_iColBtnAct = 0xFF0F2630;
			m_iColTabBg = 0xFF060C10;
		}
		else if (m_iBrightMode == BRIGHT_NVG)
		{
			m_iColBg = 0xFF010402;
			m_iColBar = 0xFF030A05;
			m_iColFrame = 0xFF1B4A2A;
			m_iColLabel = 0xFF36D268;
			m_iColText = 0xFF9EE8B2;
			m_iColAccent = 0xFF4CF082;
			m_iColGood = 0xFF30E860;
			m_iColWarn = 0xFFB8CE38;
			m_iColCrit = 0xFFE86A30;
			m_iColDim = 0xFF355C40;
			m_iColBtnBg = 0xFF06160B;
			m_iColBtnAct = 0xFF0E3019;
			m_iColTabBg = 0xFF040E07;
		}
		else
		{
			m_iColBg = C_BG;
			m_iColBar = 0xFF0A141A;
			m_iColFrame = C_FRAME;
			m_iColLabel = C_LABEL;
			m_iColText = C_WHITE;
			m_iColAccent = C_CYAN;
			m_iColGood = C_GREEN;
			m_iColWarn = C_AMBER;
			m_iColCrit = C_RED;
			m_iColDim = C_DIM;
			m_iColBtnBg = 0xFF102028;
			m_iColBtnAct = 0xFF143442;
			m_iColTabBg = 0xFF0A141A;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected int GetActivePortalCount()
	{
		if (m_iLayoutMode == LAYOUT_DUAL)
			return 2;
		if (m_iLayoutMode == LAYOUT_WIDE)
			return 3;
		return 4;
	}

	//------------------------------------------------------------------------------------------------
	protected bool GetPortalRect(int portalIdx, out float x0, out float y0, out float x1, out float y1)
	{
		if (m_iLayoutMode == LAYOUT_DUAL)
		{
			if (portalIdx == 0) { x0 = 6; y0 = 48; x1 = 796; y1 = 618; return true; }
			if (portalIdx == 1) { x0 = 804; y0 = 48; x1 = 1594; y1 = 618; return true; }
			return false;
		}
		if (m_iLayoutMode == LAYOUT_WIDE)
		{
			if (portalIdx == 0) { x0 = 6; y0 = 48; x1 = 1040; y1 = 618; return true; }
			if (portalIdx == 1) { x0 = 1046; y0 = 48; x1 = 1594; y1 = 330; return true; }
			if (portalIdx == 2) { x0 = 1046; y0 = 334; x1 = 1594; y1 = 618; return true; }
			return false;
		}

		// Classic 4-portal panoramic layout
		if (portalIdx == 0) { x0 = 6; y0 = 48; x1 = 596; y1 = 618; return true; }
		if (portalIdx == 1) { x0 = 602; y0 = 48; x1 = 1098; y1 = 330; return true; }
		if (portalIdx == 2) { x0 = 602; y0 = 334; x1 = 1098; y1 = 618; return true; }
		if (portalIdx == 3) { x0 = 1104; y0 = 48; x1 = 1594; y1 = 618; return true; }
		return false;
	}

	//------------------------------------------------------------------------------------------------
	protected string LayoutShortName()
	{
		if (m_iLayoutMode == LAYOUT_DUAL)
			return "2H";
		if (m_iLayoutMode == LAYOUT_WIDE)
			return "WIDE";
		return "4P";
	}

	//------------------------------------------------------------------------------------------------
	protected string BrightShortName()
	{
		if (m_iBrightMode == BRIGHT_NGT)
			return "NGT";
		if (m_iBrightMode == BRIGHT_NVG)
			return "NVG";
		return "DAY";
	}

	//------------------------------------------------------------------------------------------------
	protected void DestroyEotsFeed()
	{
		BaseWorld world = GetGame().GetWorld();
		if (world && m_EotsCam)
			world.SetCameraPostProcessEffect(EOTS_CAM_INDEX, 10, PostProcessEffectType.ThermalImaging, string.Empty);

		if (m_wEotsFeed)
		{
			m_wEotsFeed.RemoveFromHierarchy();
			m_wEotsFeed = null;
		}
		if (m_wBigEotsFeed)
		{
			m_wBigEotsFeed.RemoveFromHierarchy();
			m_wBigEotsFeed = null;
		}
		if (m_EotsCam)
		{
			delete m_EotsCam;
			m_EotsCam = null;
		}

		m_iAppliedEotsPal = -1;
		m_fAppliedEotsFov = -1.0;
		m_bEotsFeedVisible = false;
	}

	//------------------------------------------------------------------------------------------------
	protected void ComputeEotsVideoRect(int portalIdx, out float vx0, out float vy0, out float vx1, out float vy1)
	{
		float px0 = 6;
		float py0 = 48;
		float px1 = 596;
		float py1 = 618;
		GetPortalRect(portalIdx, px0, py0, px1, py1);

		float cy0 = py0 + 30;
		bool compact = (py1 - cy0) < 320.0;
		vx0 = px0 + 8;
		vx1 = px1 - 8;
		vy0 = cy0 + 26;
		if (compact)
			vy1 = py1 - 84;
		else
			vy1 = py1 - 102;
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateEotsFeed(IEntity owner, F35R_SystemsManagerComponent sys, bool powered, bool firstPerson, bool hudVisible)
	{
		m_bEotsFeedVisible = false;
		if (!owner || !sys || System.IsConsoleApp())
			return;

		int eotsPortal = -1;
		int pCount = GetActivePortalCount();
		for (int i = 0; i < pCount; i++)
		{
			if (m_aPortalPage[i] == PG_EOTS)
			{
				eotsPortal = i;
				break;
			}
		}

		F35R_EotsLaserComponent eots = m_Flight.F35R_GetEots();
		bool showFeed = powered && m_fBootT >= 1.6 && (firstPerson || (s_bBig && hudVisible)) && sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_EOTS_OPR) && eots != null && eotsPortal >= 0;
		BaseWorld world = owner.GetWorld();
		if (!showFeed || !world)
		{
			if (m_wEotsFeed)
				m_wEotsFeed.SetVisible(false);
			if (m_wBigEotsFeed)
				m_wBigEotsFeed.SetVisible(false);
			return;
		}

		ComputeEotsVideoRect(eotsPortal, m_fEotsVx0, m_fEotsVy0, m_fEotsVx1, m_fEotsVy1);
		if (m_fEotsVx1 <= m_fEotsVx0 + 20 || m_fEotsVy1 <= m_fEotsVy0 + 20)
			return;

		if (!m_EotsCam)
		{
			m_EotsCam = ScriptCamera.Cast(GetGame().SpawnEntity(ScriptCamera, world));
			if (!m_EotsCam)
				return;
			m_EotsCam.Index = EOTS_CAM_INDEX;
			m_EotsCam.FreeFly = false;
			world.SetCameraNearPlane(EOTS_CAM_INDEX, 0.5);
			world.SetCameraFarPlane(EOTS_CAM_INDEX, 8000.0);
			m_iAppliedEotsPal = -1;
			m_fAppliedEotsFov = -1.0;
		}

		vector camMat[4];
		if (eots.ComputeCameraTransform(camMat))
			m_EotsCam.SetTransform(camMat);

		float targetFov = eots.GetZoomFovDeg();
		if (Math.AbsFloat(targetFov - m_fAppliedEotsFov) > 0.05)
		{
			world.SetCameraVerticalFOV(EOTS_CAM_INDEX, targetFov);
			m_fAppliedEotsFov = targetFov;
		}

		int targetPal = eots.GetThermalPalette();
		if (targetPal != m_iAppliedEotsPal)
		{
			world.SetCameraPostProcessEffect(EOTS_CAM_INDEX, 10, PostProcessEffectType.ThermalImaging, eots.GetThermalFilterMaterial());
			m_iAppliedEotsPal = targetPal;
		}

		WorkspaceWidget ws = GetGame().GetWorkspace();
		WidgetFlags passive = WidgetFlags.VISIBLE | WidgetFlags.IGNORE_CURSOR | WidgetFlags.NOFOCUS;

		if (ws && m_wRT && !m_wEotsFeed)
		{
			m_wEotsFeed = RenderTargetWidget.Cast(ws.CreateWidget(WidgetType.RenderTargetWidgetTypeID, passive, new Color(1, 1, 1, 1), 0, m_wRT));
			if (m_wEotsFeed)
			{
				m_wEotsFeed.SetWorld(world, EOTS_CAM_INDEX);
				m_wEotsFeed.SetResolutionScale(0.5, 0.5);
			}
		}

		if (ws && m_wBig && !m_wBigEotsFeed)
		{
			m_wBigEotsFeed = RenderTargetWidget.Cast(ws.CreateWidget(WidgetType.RenderTargetWidgetTypeID, passive, new Color(1, 1, 1, 1), 0, m_wBig));
			if (m_wBigEotsFeed)
			{
				m_wBigEotsFeed.SetWorld(world, EOTS_CAM_INDEX);
				m_wBigEotsFeed.SetResolutionScale(0.5, 0.5);
			}
		}

		if (m_wEotsFeed)
		{
			FrameSlot.SetAnchorMin(m_wEotsFeed, 0, 0);
			FrameSlot.SetAnchorMax(m_wEotsFeed, 0, 0);
			FrameSlot.SetPos(m_wEotsFeed, m_fEotsVx0, m_fEotsVy0);
			FrameSlot.SetSize(m_wEotsFeed, m_fEotsVx1 - m_fEotsVx0, m_fEotsVy1 - m_fEotsVy0);
			m_wEotsFeed.SetVisible(firstPerson);
		}

		if (m_wBigEotsFeed)
		{
			FrameSlot.SetAnchorMin(m_wBigEotsFeed, 0, 0);
			FrameSlot.SetAnchorMax(m_wBigEotsFeed, 0, 0);
			FrameSlot.SetPos(m_wBigEotsFeed, m_fEotsVx0, m_fEotsVy0);
			FrameSlot.SetSize(m_wBigEotsFeed, m_fEotsVx1 - m_fEotsVx0, m_fEotsVy1 - m_fEotsVy0);
			m_wBigEotsFeed.SetVisible(s_bBig && hudVisible);
		}

		m_bEotsFeedVisible = true;
	}

	//------------------------------------------------------------------------------------------------
	override void Destroy()
	{
		DestroyEotsFeed();

		if (m_Flight)
		{
			F35R_SystemsManagerComponent sys = m_Flight.F35R_GetSystems();
			if (sys && sys.GetLocalPcd() == this)
				sys.SetLocalPcd(null);
		}

		m_bRegisteredSys = false;
		m_aHotspots.Clear();
		super.Destroy();
	}

	//------------------------------------------------------------------------------------------------
	override void Update(float dt, string warn, bool hudVisible)
	{
		if (!m_Flight)
		{
			super.Update(dt, warn, hudVisible);
			return;
		}

		F35R_SystemsManagerComponent sys = m_Flight.F35R_GetSystems();
		if (!sys)
		{
			super.Update(dt, warn, hudVisible);
			return;
		}

		if (!m_bPortalsInit)
		{
			m_aPortalPage[0] = PG_TSD;
			m_aPortalPage[1] = PG_EOTS;
			m_aPortalPage[2] = PG_ENG;
			m_aPortalPage[3] = PG_SMS;
			m_bPortalsInit = true;
		}

		if (!m_bRegisteredSys)
		{
			sys.SetLocalPcd(this);
			m_bRegisteredSys = true;
		}

		if (!m_wCanvas)
			return;

		m_sWarn = warn;
		m_fBlink += dt;
		if (m_fBlink > 1.0)
			m_fBlink -= 1.0;

		if (m_fPressFlashT > 0.0)
		{
			m_fPressFlashT -= dt;
			if (m_fPressFlashT < 0.0)
				m_fPressFlashT = 0.0;
		}

		IEntity owner = m_Flight.GetOwner();
		vector pos = owner.GetOrigin();
		if (m_Flight.m_bWeightOnWheels && m_Flight.GetSpeedKmh() < 5)
		{
			s_vHome = pos;
			s_bHome = true;
		}

		if (m_wBig)
			m_wBig.SetVisible(s_bBig && hudVisible);

		bool firstPerson = true;
		ChimeraCharacter pilot = ChimeraCharacter.Cast(m_Flight.GetActivePilot());
		if (pilot && pilot.GetCharacterController())
			firstPerson = !pilot.GetCharacterController().IsInThirdPersonView();

		if (firstPerson)
			UpdateTouchCursor(owner);
		else
		{
			m_bCursorValid = false;
			m_iHoveredIdx = -1;
		}

		if (m_wRT)
		{
			if (!firstPerson)
				m_wRT.SetMaxFPS(1);
			else if (m_bCursorValid)
				m_wRT.SetMaxFPS(20);
			else
				m_wRT.SetMaxFPS(12);
		}

		if (!firstPerson && !s_bBig)
			return;

		WorkspaceWidget ws = GetGame().GetWorkspace();
		if (ws)
		{
			float physH = ws.GetHeight();
			float refH = ws.DPIUnscale(ws.GetHeight());
			if (physH > 0 && refH > 0)
				m_fK = physH / refH;
		}
		s_fK = m_fK;

		float km = 5.0 * Math.Pow(2, s_iRange);
		float mpp = km * 1000.0 / TSD_R;
		m_fTerrainTimer -= dt;
		vector moved = pos - m_vMapCenter;
		moved[1] = 0;
		if (m_fTerrainTimer <= 0 || mpp != m_fMapMpp || m_fK != m_fTerrainK || moved.Length() > mpp * 40)
		{
			m_fTerrainTimer = 0.5;
			if (mpp != m_fMapMpp || m_fK != m_fTerrainK || moved.Length() > mpp * 1.5)
				BuildTerrain(pos, mpp);
		}

		bool powered = m_Flight.IsAvionicsPowered();
		if (powered && !m_bPowered)
		{
			m_fBootT = 0;
			m_fDrawTimer = 0;
		}
		if (!powered && m_bPowered)
			m_fDrawTimer = 0;

		m_bPowered = powered;
		m_fBootT += dt;

		UpdateEotsFeed(owner, sys, powered, firstPerson, hudVisible);

		m_fDrawTimer -= dt;
		if (m_fDrawTimer > 0)
			return;

		if (m_bCursorValid || m_fPressFlashT > 0.0)
			m_fDrawTimer = 0.08;
		else
			m_fDrawTimer = 0.15;

		ApplyTheme();
		m_aCmds.Clear();
		m_aHotspots.Clear();

		if (!powered || m_fBootT < 1.6)
		{
			Rect(0, 0, W, H, 0xFF010203);
			if (powered)
			{
				float bootK = Math.Clamp(m_fBootT / 1.6, 0, 1);
				Text(W * 0.5, H * 0.5 - 78, "F-35B LIGHTNING II", 52, m_iColLabel, 1);
				Text(W * 0.5, H * 0.5 - 8, "PCD / ICAS BLOCK 4 STARTUP", 22, m_iColText, 1);
				Box(W * 0.5 - 260, H * 0.5 + 42, W * 0.5 + 260, H * 0.5 + 64, m_iColFrame, 2);
				Rect(W * 0.5 - 256, H * 0.5 + 46, W * 0.5 - 256 + 512 * bootK, H * 0.5 + 60, m_iColGood);
				Text(W * 0.5, H * 0.5 + 78, string.Format("BIT %1%%  BUS CHECK", Math.Round(bootK * 100.0)), 15, m_iColDim, 1);
			}

			PushCanvas();
			return;
		}

		// Background with transparent cutout for live EOTS RenderTarget feed
		if (m_bEotsFeedVisible)
		{
			Rect(0, 0, W, m_fEotsVy0, m_iColBg);
			Rect(0, m_fEotsVy1, W, H, m_iColBg);
			Rect(0, m_fEotsVy0, m_fEotsVx0, m_fEotsVy1, m_iColBg);
			Rect(m_fEotsVx1, m_fEotsVy0, W, m_fEotsVy1, m_iColBg);
		}
		else
		{
			Rect(0, 0, W, H, m_iColBg);
		}

		DrawTopBar(sys);

		int pCount = GetActivePortalCount();
		for (int i = 0; i < pCount; i++)
		{
			float px0 = 0;
			float py0 = 0;
			float px1 = 0;
			float py1 = 0;
			if (GetPortalRect(i, px0, py0, px1, py1))
				DrawPortal(i, px0, py0, px1, py1, pos, km, sys);
		}

		// Hover highlight & tactile crosshair cursor
		if (m_bCursorValid)
		{
			if (m_iHoveredIdx >= 0 && m_iHoveredIdx < m_aHotspots.Count())
			{
				F35R_PcdHotspot hs = m_aHotspots[m_iHoveredIdx];
				Box(hs.x0 - 2, hs.y0 - 2, hs.x1 + 2, hs.y1 + 2, m_iColAccent, 3);
			}

			Line(m_fCursorX - 13, m_fCursorY, m_fCursorX - 4, m_fCursorY, m_iColAccent, 2);
			Line(m_fCursorX + 4, m_fCursorY, m_fCursorX + 13, m_fCursorY, m_iColAccent, 2);
			Line(m_fCursorX, m_fCursorY - 13, m_fCursorX, m_fCursorY - 4, m_iColAccent, 2);
			Line(m_fCursorX, m_fCursorY + 4, m_fCursorX, m_fCursorY + 13, m_iColAccent, 2);
		}

		PushCanvas();
	}

	//------------------------------------------------------------------------------------------------
	protected void PushCanvas()
	{
		m_wCanvas.SetDrawCommands(m_aCmds);
		if (m_wBigCanvas && s_bBig)
			m_wBigCanvas.SetDrawCommands(m_aCmds);
	}

	//------------------------------------------------------------------------------------------------
	protected bool RayTri(vector orig, vector dir, vector v0, vector v1, vector v2, out float t, out float b1, out float b2)
	{
		vector e1 = v1 - v0;
		vector e2 = v2 - v0;
		vector h = SCR_Math3D.Cross(dir, e2);
		float a = vector.Dot(e1, h);
		if (Math.AbsFloat(a) < 0.00001)
			return false;

		float f = 1.0 / a;
		vector s = orig - v0;
		b1 = f * vector.Dot(s, h);
		if (b1 < -0.0001 || b1 > 1.0001)
			return false;

		vector q = SCR_Math3D.Cross(s, e1);
		b2 = f * vector.Dot(dir, q);
		if (b2 < -0.0001 || (b1 + b2) > 1.0001)
			return false;

		t = f * vector.Dot(e2, q);
		return t > 0.05 && t <= 2.2;
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateTouchCursor(IEntity owner)
	{
		m_bCursorValid = false;
		m_iHoveredIdx = -1;
		if (!owner || !m_bPowered)
			return;

		CameraManager cm = GetGame().GetCameraManager();
		if (!cm || !cm.CurrentCamera())
			return;

		vector camM[4];
		cm.CurrentCamera().GetTransform(camM);
		vector oLocal = owner.CoordToLocal(camM[3]);
		vector dLocal = owner.VectorToLocal(camM[2]);

		float t = 0;
		float b1 = 0;
		float b2 = 0;
		float u = 0;
		float v = 0;
		bool hit = false;

		if (RayTri(oLocal, dLocal, P_TL, P_TR, P_BR, t, b1, b2))
		{
			u = b1 + b2;
			v = b2;
			hit = true;
		}
		else if (RayTri(oLocal, dLocal, P_TL, P_BR, P_BL, t, b1, b2))
		{
			u = b1;
			v = b1 + b2;
			hit = true;
		}

		if (!hit)
			return;

		u = Math.Clamp(u, 0.0, 1.0);
		v = Math.Clamp(v, 0.0, 1.0);

		m_bCursorValid = true;
		m_fCursorX = u * W;
		m_fCursorY = v * H;

		for (int i = m_aHotspots.Count() - 1; i >= 0; i--)
		{
			if (m_aHotspots[i].Contains(m_fCursorX, m_fCursorY))
			{
				m_iHoveredIdx = i;
				break;
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected int SelCol(bool cond, int colTrue, int colFalse)
	{
		if (cond)
			return colTrue;
		return colFalse;
	}

	protected string SelStr(bool cond, string strTrue, string strFalse)
	{
		if (cond)
			return strTrue;
		return strFalse;
	}

	//------------------------------------------------------------------------------------------------
	protected void Button(float x0, float y0, float x1, float y1, string text, int fg, int bg, int border, int actionId, int param, string hoverLabel, float txtSize = 14)
	{
		int idx = m_aHotspots.Count();
		m_aHotspots.Insert(new F35R_PcdHotspot(x0, y0, x1, y1, actionId, param, hoverLabel));

		bool hovered = m_bCursorValid && (m_fCursorX >= x0 && m_fCursorX <= x1 && m_fCursorY >= y0 && m_fCursorY <= y1);
		bool flashed = m_fPressFlashT > 0.0 && actionId == m_iLastActId && param == m_iLastActParam;

		int drawBg = bg;
		int drawBorder = border;
		int drawThick = 1;
		if (flashed)
		{
			drawBg = m_iColBtnAct;
			drawBorder = m_iColText;
			drawThick = 2;
		}
		else if (hovered)
		{
			drawBg = m_iColBtnAct;
			drawBorder = m_iColAccent;
			drawThick = 2;
		}

		Rect(x0, y0, x1, y1, drawBg);
		// Subtle top specular highlight strip for crisp mil-spec tactile button look
		Line(x0 + 2, y0 + 1, x1 - 2, y0 + 1, m_iColDim, 1);
		Box(x0, y0, x1, y1, drawBorder, drawThick);
		Text((x0 + x1) * 0.5, (y0 + y1) * 0.5 - txtSize * 0.55, text, txtSize, fg, 1);
		if (hovered)
			m_iHoveredIdx = idx;
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawBarGauge(float x0, float y0, float x1, float y1, float frac, int fillCol, string label, string valTxt)
	{
		float k = Math.Clamp(frac, 0.0, 1.0);
		Rect(x0, y0, x1, y1, m_iColTabBg);
		if (k > 0.01)
			Rect(x0 + 2, y0 + 2, x0 + 2 + (x1 - x0 - 4) * k, y1 - 2, fillCol);
		Box(x0, y0, x1, y1, m_iColFrame, 1);
		Text(x0 + 6, y0 + (y1 - y0) * 0.5 - 7, label, 13, m_iColText, 0);
		Text(x1 - 6, y0 + (y1 - y0) * 0.5 - 7, valTxt, 13, m_iColText, 2);
	}

	//------------------------------------------------------------------------------------------------
	protected string PageShortName(int pg)
	{
		switch (pg)
		{
			case PG_TSD: return "TSD";
			case PG_ENG: return "ENG";
			case PG_SYS: return "SYS";
			case PG_SMS: return "SMS";
			case PG_NAV: return "CNI";
			case PG_EOTS: return "EOTS";
			case PG_EFI: return "EFI";
			case PG_BIT: return "BIT";
		}
		return "TSD";
	}

	//------------------------------------------------------------------------------------------------
	// Top Status & Function Access Bar (FAB) (`y = 0..44`)
	//------------------------------------------------------------------------------------------------
	protected void DrawTopBar(F35R_SystemsManagerComponent sys)
	{
		Rect(0, 0, W, 44, m_iColBar);
		Line(0, 44, W, 44, m_iColFrame, 2);

		F35R_ElectricalBusComponent bus = m_Flight.F35R_GetBus();
		string pwrTxt = "PWR:OFF";
		int pwrCol = m_iColCrit;
		if (bus)
		{
			EF35R_PowerState p = bus.GetPowerState();
			if (p == EF35R_PowerState.BATT) { pwrTxt = "BATT BUS"; pwrCol = m_iColWarn; }
			else if (p == EF35R_PowerState.IPP) { pwrTxt = "IPP BUS"; pwrCol = m_iColAccent; }
			else if (p == EF35R_PowerState.MAIN_GEN) { pwrTxt = "MAIN GEN"; pwrCol = m_iColGood; }
		}
		else if (m_Flight.IsAvionicsPowered())
		{
			pwrTxt = "PWR:ON";
			pwrCol = m_iColGood;
		}
		Rect(6, 6, 132, 38, m_iColTabBg);
		Box(6, 6, 132, 38, pwrCol, 1);
		Text(69, 13, pwrTxt, 15, pwrCol, 1);

		bool armed = m_Flight.HasFlag(COC_F35_FlightComponent.F_MASTERARM);
		int armCol = m_iColGood;
		int armBg = 0xFF0E2414;
		string armTxt = "MSTR SAFE";
		if (armed)
		{
			armCol = m_iColCrit;
			armBg = 0xFF3A1010;
			armTxt = "MSTR ARM";
		}
		Button(140, 6, 294, 38, armTxt, armCol, armBg, armCol, ACT_MASTER_ARM, 0, "Toggle Master Arm", 15);

		// Master Caution + Priority RWR / Physiology Alerts + ACK
		F35R_SensorSuiteComponent sens = m_Flight.F35R_GetSensors();
		F35R_PhysiologyComponent phys = m_Flight.F35R_GetPhysiology();

		bool unacked = sys.HasUnackedCaution();
		string cTxt = sys.GetPrimaryCautionText();
		int cCol = m_iColGood;
		int cBg = 0xFF0C1E14;
		if (sys.GetActiveCautions() != 0)
		{
			if (unacked && m_fBlink < 0.5) { cCol = 0xFF000000; cBg = m_iColWarn; }
			else { cCol = m_iColWarn; cBg = 0xFF2D2006; }
		}

		if (sens && sens.GetMaxRwrLevel() >= 3)
		{
			cTxt = "RWR LOCK";
			if (m_fBlink < 0.5) { cCol = 0xFF000000; cBg = m_iColCrit; }
			else { cCol = m_iColCrit; cBg = 0xFF3A0C0C; }
		}
		else if (phys && phys.IsGLoc())
		{
			cTxt = "G-LOC";
			cCol = 0xFFFFFFFF;
			cBg = m_iColCrit;
		}
		else if (sens && sens.GetMaxRwrLevel() == 2)
		{
			cTxt = "RWR TRK";
			if (m_fBlink < 0.5) { cCol = 0xFF000000; cBg = m_iColWarn; }
			else { cCol = m_iColWarn; cBg = 0xFF2D2006; }
		}
		else if (phys && phys.GetHypoxia() > 0.25)
		{
			cTxt = "HYPOXIA";
			cCol = m_iColWarn;
			cBg = 0xFF2D2006;
		}

		Rect(302, 6, 586, 38, cBg);
		Box(302, 6, 586, 38, m_iColFrame, 1);
		Text(444, 13, "ICAS: " + cTxt, 15, cCol, 1);
		Button(594, 6, 668, 38, "ACK", m_iColText, m_iColBtnBg, m_iColFrame, ACT_ACK_CAUT, 0, "Acknowledge Master Caution", 14);

		// Gross Weight & VL Envelope + Fuel quick readout
		F35R_FlightModelComponent fm = m_Flight.F35R_GetFlightModel();
		if (fm)
		{
			float gwKg = fm.GetGrossWeightKg();
			bool vlOk = gwKg <= fm.GetMaxVerticalLandingKg();
			Text(680, 13, string.Format("GW %1", Math.Round(gwKg)), 15, m_iColText, 0);
			Text(782, 13, SelStr(vlOk, "VL OK", "VL OVWT"), 15, SelCol(vlOk, m_iColGood, m_iColWarn), 0);
		}

		// Laser / TACAN quick readout
		Text(886, 13, string.Format("LSR %1  TCN %2", sys.GetLaserCode(), sys.GetTacanString()), 15, m_iColLabel, 0);

		// Brightness mode, Layout mode, and Big View buttons (FAB right cluster)
		Button(1272, 6, 1368, 38, "BRT:" + BrightShortName(), m_iColAccent, m_iColBtnBg, m_iColFrame, ACT_CYCLE_BRIGHT, 0, "Cycle DAY / NGT / NVG", 13);
		Button(1376, 6, 1478, 38, "LYT:" + LayoutShortName(), m_iColText, m_iColBtnBg, m_iColFrame, ACT_CYCLE_LAYOUT, 0, "Cycle 4P / 2H / WIDE", 13);

		string bvTxt = SelStr(s_bBig, "BIG:ON", "BIG");
		int bvCol = SelCol(s_bBig, m_iColAccent, m_iColText);
		Button(1486, 6, 1592, 38, bvTxt, bvCol, m_iColBtnBg, SelCol(s_bBig, m_iColAccent, m_iColFrame), ACT_BIG_VIEW, 0, "Toggle Big PCD View", 14);
	}

	//------------------------------------------------------------------------------------------------
	// Portal Frame & Page Tabs
	//------------------------------------------------------------------------------------------------
	protected void DrawPortal(int portalIdx, float x0, float y0, float x1, float y1, vector pos, float km, F35R_SystemsManagerComponent sys)
	{
		Box(x0, y0, x1, y1, m_iColFrame, 2);
		Rect(x0 + 1, y0 + 1, x1 - 1, y0 + 28, m_iColTabBg);

		int activePg = m_aPortalPage[portalIdx];
		float pw = x1 - x0 - 4;
		float tw = pw / 8.0;
		for (int p = 0; p < 8; p++)
		{
			float bx0 = x0 + 2 + p * tw;
			float bx1 = bx0 + tw - 2;
			int fg = m_iColDim;
			int bg = m_iColTabBg;
			int br = m_iColFrame;
			if (p == activePg)
			{
				fg = m_iColAccent;
				bg = m_iColBtnAct;
				br = m_iColAccent;
			}
			int pCode = (portalIdx << 4) | p;
			Button(bx0, y0 + 2, bx1, y0 + 26, PageShortName(p), fg, bg, br, ACT_SET_PORTAL, pCode, string.Format("P%1 -> %2", portalIdx + 1, PageShortName(p)), 12);
		}

		float cy0 = y0 + 30;
		switch (activePg)
		{
			case PG_TSD: DrawPortalTsd(x0, cy0, x1, y1, pos, km, sys); break;
			case PG_ENG: DrawPortalEng(x0, cy0, x1, y1, sys); break;
			case PG_SYS: DrawPortalSys(x0, cy0, x1, y1, sys); break;
			case PG_SMS: DrawPortalSms(x0, cy0, x1, y1); break;
			case PG_NAV: DrawPortalNav(x0, cy0, x1, y1, sys); break;
			case PG_EOTS: DrawPortalEots(x0, cy0, x1, y1, sys); break;
			case PG_EFI: DrawPortalEfi(x0, cy0, x1, y1); break;
			case PG_BIT: DrawPortalBit(x0, cy0, x1, y1, sys); break;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawPortalTsd(float x0, float y0, float x1, float y1, vector pos, float km, F35R_SystemsManagerComponent sys)
	{
		float cx = TSD_CX;
		float cy = TSD_CY;
		float r = TSD_R;
		float mpp = (km * 1000.0) / TSD_R;

		if (m_iLayoutMode == LAYOUT_QUAD && x0 < 20 && y1 > 500)
		{
			foreach (CanvasWidgetCommand t : m_aTerrain)
				m_aCmds.Insert(t);
			DrawTsd(pos, km);
		}
		else
		{
			cx = (x0 + x1) * 0.5;
			cy = (y0 + y1 - 24) * 0.5;
			r = Math.Min(x1 - x0, y1 - y0 - 46) * 0.42;
			mpp = (km * 1000.0) / Math.Max(r, 1.0);
			Box(cx - r, cy - r, cx + r, cy + r, m_iColFrame, 1);
			Line(cx - r, cy, cx + r, cy, m_iColFrame, 1);
			Line(cx, cy - r, cx, cy + r, m_iColFrame, 1);
			// Ownship chevron
			Line(cx, cy - 10, cx - 7, cy + 8, m_iColText, 2);
			Line(cx, cy - 10, cx + 7, cy + 8, m_iColText, 2);
			Text(cx, cy - r + 8, string.Format("TSD %1 KM", km), 14, m_iColLabel, 1);
		}

		F35R_SensorSuiteComponent sens = m_Flight.F35R_GetSensors();
		int plotCount = 0;
		int rwrCount = 0;
		int madlCount = 0;
		float rcsM2 = 0.005;

		if (COC_F35_FlightComponent.s_aJets)
		{
			IEntity myOwner = m_Flight.GetOwner();
			foreach (GenericComponent gc : COC_F35_FlightComponent.s_aJets)
			{
				COC_F35_FlightComponent otherJet = COC_F35_FlightComponent.Cast(gc);
				if (!otherJet || !otherJet.GetOwner() || otherJet.GetOwner() == myOwner)
					continue;
				vector dp = otherJet.GetOwner().GetOrigin() - pos;
				float sx = cx + dp[0] / mpp;
				float sy = cy - dp[2] / mpp;
				if (sx >= x0 + 10 && sx <= x1 - 10 && sy >= y0 + 10 && sy <= y1 - 40)
				{
					Box(sx - 5, sy - 5, sx + 5, sy + 5, m_iColAccent, 2);
					Text(sx + 8, sy - 6, "FL", 10, m_iColAccent, 0);
				}
			}
		}

		if (sens)
		{
			rcsM2 = sens.GetCurrentRcsM2();

			array<ref RDF_RadarTarget> plots = sens.GetPlots();
			if (plots)
			{
				foreach (RDF_RadarTarget tgt : plots)
				{
					if (!tgt || !tgt.m_Detected)
						continue;
					plotCount++;
					vector tp = tgt.m_Position - pos;
					float px = cx + tp[0] / mpp;
					float py = cy - tp[2] / mpp;
					if (px >= x0 + 8 && px <= x1 - 8 && py >= y0 + 8 && py <= y1 - 40)
					{
						Line(px, py - 6, px + 6, py, m_iColWarn, 2);
						Line(px + 6, py, px, py + 6, m_iColWarn, 2);
						Line(px, py + 6, px - 6, py, m_iColWarn, 2);
						Line(px - 6, py, px, py - 6, m_iColWarn, 2);
					}
				}
			}

			array<ref RDF_RadarDatalinkTrack> madlTracks = sens.GetMadlTracks();
			if (madlTracks)
			{
				foreach (RDF_RadarDatalinkTrack dt : madlTracks)
				{
					if (!dt)
						continue;
					madlCount++;
					vector mp = dt.m_WorldPos - pos;
					float mx = cx + mp[0] / mpp;
					float my = cy - mp[2] / mpp;
					if (mx >= x0 + 8 && mx <= x1 - 8 && my >= y0 + 8 && my <= y1 - 40)
					{
						Line(mx, my - 7, mx + 6, my + 5, m_iColAccent, 1.8);
						Line(mx + 6, my + 5, mx - 6, my + 5, m_iColAccent, 1.8);
						Line(mx - 6, my + 5, mx, my - 7, m_iColAccent, 1.8);
						float vLen = Math.Sqrt(dt.m_Velocity[0] * dt.m_Velocity[0] + dt.m_Velocity[2] * dt.m_Velocity[2]);
						if (vLen > 5.0)
							Line(mx, my, mx + (dt.m_Velocity[0] / vLen) * 14.0, my - (dt.m_Velocity[2] / vLen) * 14.0, m_iColAccent, 1.4);
					}
				}
			}

			array<ref RDF_RadarRwrThreat> threats = sens.GetRwrThreats();
			if (threats)
			{
				rwrCount = threats.Count();
				foreach (RDF_RadarRwrThreat th : threats)
				{
					if (!th)
						continue;
					float brgRad = th.m_BearingDeg * Math.DEG2RAD;
					float ux = Math.Cos(brgRad);
					float uy = -Math.Sin(brgRad);
					int rCol = m_iColGood;
					string rTag = "S";
					if (th.m_Level == ERDF_RadarRwrLevel.RDF_RWR_TRACK)
					{
						rCol = m_iColWarn;
						rTag = "T";
					}
					else if (th.m_Level >= ERDF_RadarRwrLevel.RDF_RWR_LOCK)
					{
						rCol = m_iColCrit;
						rTag = "L";
					}

					float rr0 = r * 0.48;
					float rr1 = r * 0.92;
					Line(cx + ux * rr0, cy + uy * rr0, cx + ux * rr1, cy + uy * rr1, rCol, 2);
					Text(cx + ux * (rr1 + 10), cy + uy * (rr1 + 10) - 6, rTag, 13, rCol, 1);
				}
			}
		}

		Text(x0 + 10, y0 + 6, string.Format("RDR:%1  MDL:%2  RWR:%3  RCS:%4", plotCount, madlCount, rwrCount, Math.Round(rcsM2 * 1000.0) * 0.001), 13, SelCol(rcsM2 < 0.05, m_iColGood, m_iColWarn), 0);

		bool radarOn = sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_RADAR_OPR);
		bool rwrOn = sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_RWR_OPR);
		float by1 = y1 - 6;
		float by0 = by1 - 30;
		float bw = (x1 - x0 - 24) / 5.0;
		Button(x0 + 6, by0, x0 + 6 + bw - 2, by1, "RNG-", m_iColText, m_iColBtnBg, m_iColFrame, ACT_RANGE_DELTA, -1, "TSD Range In", 13);
		Button(x0 + 6 + bw, by0, x0 + 6 + bw * 2 - 2, by1, "RNG+", m_iColText, m_iColBtnBg, m_iColFrame, ACT_RANGE_DELTA, 1, "TSD Range Out", 13);
		Button(x0 + 6 + bw * 2, by0, x0 + 6 + bw * 3 - 2, by1, "RDR", SelCol(radarOn, m_iColGood, m_iColDim), m_iColBtnBg, SelCol(radarOn, m_iColGood, m_iColFrame), ACT_TOGGLE_SYS, F35R_SystemsManagerComponent.SYS_RADAR_OPR, "Toggle AESA Radar", 13);
		Button(x0 + 6 + bw * 3, by0, x0 + 6 + bw * 4 - 2, by1, "RWR", SelCol(rwrOn, m_iColGood, m_iColDim), m_iColBtnBg, SelCol(rwrOn, m_iColGood, m_iColFrame), ACT_TOGGLE_SYS, F35R_SystemsManagerComponent.SYS_RWR_OPR, "Toggle RWR / EW", 13);
		Button(x0 + 6 + bw * 4, by0, x1 - 6, by1, string.Format("WPT%1", sys.GetSteerpointIndex()), m_iColAccent, m_iColBtnBg, m_iColFrame, ACT_WPT_DELTA, 1, "Next Steerpoint", 13);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawPortalEng(float x0, float y0, float x1, float y1, F35R_SystemsManagerComponent sys)
	{
		float lx = x0 + 12;
		float rx = x1 - 12;
		float row = y0 + 8;
		F35R_FlightModelComponent fm = m_Flight.F35R_GetFlightModel();

		float rpmPct = m_Flight.m_fRpm * 100.0;
		float fuelKg = m_Flight.F35R_GetFuelKg();
		float extFuel = 0.0;
		F35R_DropTankComponent tanks = m_Flight.F35R_GetDropTanks();
		if (tanks && tanks.HasTanks())
			extFuel = tanks.GetExternalFuelKg();

		float ffKgS = 0.0;
		float thrustKn = 0.0;
		float vlMarginKn = 0.0;
		if (fm)
		{
			ffKgS = fm.GetFuelFlowKgS();
			thrustKn = fm.GetCurrentThrustN() * 0.001;
			vlMarginKn = fm.GetHoverThrustMargin() * 0.001;
		}

		float egtC = sys.GetEgtC();
		DrawBarGauge(lx, row, rx, row + 24, rpmPct / 110.0, SelCol(rpmPct > 100, m_iColAccent, m_iColGood), "RPM", string.Format("%1%%", Math.Round(rpmPct)));
		row += 30;
		DrawBarGauge(lx, row, rx, row + 24, (egtC - 200.0) / 900.0, SelCol(egtC > 950, m_iColWarn, m_iColGood), "EGT", string.Format("%1 C", Math.Round(egtC)));
		row += 30;
		int fCol = m_iColGood;
		if (fuelKg + extFuel <= sys.GetBingoFuelKg())
			fCol = m_iColWarn;
		string fuelStr = string.Format("%1 KG", Math.Round(fuelKg));
		if (extFuel > 0.5)
			fuelStr = string.Format("%1+%2", Math.Round(fuelKg), Math.Round(extFuel));
		DrawBarGauge(lx, row, rx, row + 24, fuelKg / 6123.0, fCol, "FUEL", fuelStr);
		row += 32;

		float mx = (x0 + x1) * 0.5 + 6;
		Text(lx, row, string.Format("THR: %1 kN", Math.Round(thrustKn)), 15, m_iColLabel, 0);
		Text(mx, row, string.Format("FF: %1 kg/s", Math.Round(ffKgS * 10.0) * 0.1), 15, m_iColText, 0);
		row += 22;
		Text(lx, row, string.Format("NOZ: %1 DEG", Math.Round(sys.GetNozzleDeg())), 15, m_iColText, 0);
		Text(mx, row, string.Format("FAN: %1 SHP", Math.Round(sys.GetLiftFanShp())), 15, m_iColAccent, 0);
		row += 22;
		Text(lx, row, string.Format("OIL: %1 PSI", Math.Round(sys.GetOilPsi())), 15, m_iColText, 0);
		Text(mx, row, string.Format("VL: %1 kN", Math.Round(vlMarginKn)), 15, SelCol(vlMarginKn >= 0, m_iColGood, m_iColCrit), 0);
		row += 22;
		Text(lx, row, string.Format("BINGO: %1 KG", sys.GetBingoFuelKg()), 14, m_iColLabel, 0);

		// ENG / FCS: live CLAW mode, CG, G-limit and STOVL propulsion split
		if (fm)
		{
			string clawName = "UA";
			int clawMode = fm.GetClawMode();
			if (clawMode == 0)
				clawName = "GND";
			else if (clawMode == 2)
				clawName = "PA";
			else if (clawMode == 3)
				clawName = "STOVL";
			else if (clawMode == 4)
				clawName = "PRO";

			int clawCol = m_iColGood;
			if (clawMode == 4 || fm.IsGLimiting() || fm.IsAoALimiting())
				clawCol = m_iColWarn;

			row += 20;
			Text(lx, row, string.Format("FCS: %1  CG %2%%MAC", clawName, Math.Round(fm.GetCgMacPct() * 10.0) * 0.1), 14, clawCol, 0);
			Text(mx, row, string.Format("G-LIM: %1", Math.Round(fm.GetActiveGLimit() * 10.0) * 0.1), 14, m_iColText, 0);
			if (y1 - 44.0 - row > 24.0 && (clawMode == 3 || sys.GetNozzleDeg() > 5.0))
			{
				row += 20;
				Text(lx, row, string.Format("LF/3B/RP: %1/%2/%3 kN", Math.Round(fm.GetLiftFanThrustN() * 0.001), Math.Round(fm.Get3BsmThrustN() * 0.001), Math.Round((fm.GetRollPostThrustLN() + fm.GetRollPostThrustRN()) * 0.001)), 14, m_iColAccent, 0);
			}
		}

		bool dump = sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_FUEL_DUMP);
		float by1 = y1 - 8;
		float by0 = by1 - 30;
		float bw = (x1 - x0 - 20) / 3.0;
		Button(x0 + 6, by0, x0 + 6 + bw - 2, by1, SelStr(dump, "DUMP:ON", "DUMP:OFF"), SelCol(dump, m_iColWarn, m_iColText), 0xFF1A1408, SelCol(dump, m_iColWarn, m_iColFrame), ACT_TOGGLE_SYS, F35R_SystemsManagerComponent.SYS_FUEL_DUMP, "Toggle Fuel Dump", 13);
		Button(x0 + 6 + bw, by0, x0 + 6 + bw * 2 - 2, by1, "BINGO-", m_iColText, m_iColBtnBg, m_iColFrame, ACT_BINGO_DELTA, -2, "Bingo -200 kg", 13);
		Button(x0 + 6 + bw * 2, by0, x1 - 6, by1, "BINGO+", m_iColText, m_iColBtnBg, m_iColFrame, ACT_BINGO_DELTA, 2, "Bingo +200 kg", 13);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawPortalSys(float x0, float y0, float x1, float y1, F35R_SystemsManagerComponent sys)
	{
		float lx = x0 + 12;
		float mx = (x0 + x1) * 0.5 + 6;
		float row = y0 + 8;

		Text(lx, row, string.Format("BUS: %1 V", Math.Round(sys.GetBusVolts())), 16, SelCol(sys.GetBusVolts() >= 200, m_iColGood, m_iColWarn), 0);
		Text(mx, row, string.Format("BATT: %1%%", Math.Round(sys.GetBattSoc())), 16, SelCol(sys.GetBattSoc() < 35, m_iColCrit, m_iColGood), 0);
		row += 26;
		Text(lx, row, string.Format("GEN LD: %1%%", Math.Round(sys.GetGenLoadPct())), 16, m_iColText, 0);
		Text(mx, row, string.Format("CAB: %1 FT", Math.Round(sys.GetCabinAltFt())), 16, m_iColText, 0);
		row += 26;
		float ha = sys.GetHydAPsi();
		float hb = sys.GetHydBPsi();
		Text(lx, row, string.Format("HYD A: %1", Math.Round(ha)), 16, SelCol(ha < 2200, m_iColWarn, m_iColGood), 0);
		Text(mx, row, string.Format("HYD B: %1", Math.Round(hb)), 16, SelCol(hb < 2200, m_iColWarn, m_iColGood), 0);
		row += 26;
		Text(lx, row, string.Format("OBOGS: %1%%", Math.Round(sys.GetObogsPct())), 16, SelCol(sys.GetObogsPct() < 75, m_iColWarn, m_iColGood), 0);
		Text(mx, row, string.Format("PAO: %1 C", Math.Round(sys.GetPaoCoolantC())), 16, SelCol(sys.GetPaoCoolantC() > 72, m_iColCrit, m_iColText), 0);
		row += 28;

		float bp = sys.GetBitProgress();
		DrawBarGauge(lx, row, x1 - 12, row + 20, bp, SelCol(sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_BIT_ACTIVE), m_iColAccent, m_iColGood), "BIT", string.Format("%1%%", Math.Round(bp * 100.0)));

		bool genOn = sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_GEN_AUTO);
		bool hydIsol = sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_HYD_ISOL);
		bool ecsOn = sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_ECS_OBOGS);
		bool bitOn = sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_BIT_ACTIVE);

		float by1 = y1 - 8;
		float by0 = by1 - 30;
		float bw = (x1 - x0 - 20) / 4.0;
		Button(x0 + 6, by0, x0 + 6 + bw - 2, by1, SelStr(genOn, "GEN:ON", "GEN:OFF"), SelCol(genOn, m_iColGood, m_iColWarn), m_iColBtnBg, m_iColFrame, ACT_TOGGLE_SYS, F35R_SystemsManagerComponent.SYS_GEN_AUTO, "Toggle GEN Auto", 12);
		Button(x0 + 6 + bw, by0, x0 + 6 + bw * 2 - 2, by1, SelStr(hydIsol, "HYD:ISO", "HYD:NRM"), SelCol(hydIsol, m_iColWarn, m_iColGood), m_iColBtnBg, m_iColFrame, ACT_TOGGLE_SYS, F35R_SystemsManagerComponent.SYS_HYD_ISOL, "Toggle HYD B Isol", 12);
		Button(x0 + 6 + bw * 2, by0, x0 + 6 + bw * 3 - 2, by1, SelStr(ecsOn, "ECS:ON", "ECS:OFF"), SelCol(ecsOn, m_iColGood, m_iColWarn), m_iColBtnBg, m_iColFrame, ACT_TOGGLE_SYS, F35R_SystemsManagerComponent.SYS_ECS_OBOGS, "Toggle ECS/OBOGS", 12);
		Button(x0 + 6 + bw * 3, by0, x1 - 6, by1, SelStr(bitOn, "BIT...", "RUN BIT"), SelCol(bitOn, m_iColAccent, m_iColText), m_iColBtnBg, m_iColFrame, ACT_TOGGLE_SYS, F35R_SystemsManagerComponent.SYS_BIT_ACTIVE, "Run Systems BIT", 12);
	}

	//------------------------------------------------------------------------------------------------
	//! Vector F-35B delta planform weapons bay & external pylon schematic.
	protected void DrawSmsPlanform(float cx, float cy, float scale, bool baysOpen, bool armed, bool hasTanks, float extRcs)
	{
		// Fuselage + swept delta wings
		Line(cx, cy - 82 * scale, cx - 18 * scale, cy - 26 * scale, m_iColAccent, 2);
		Line(cx, cy - 82 * scale, cx + 18 * scale, cy - 26 * scale, m_iColAccent, 2);
		Line(cx - 18 * scale, cy - 26 * scale, cx - 96 * scale, cy + 28 * scale, m_iColAccent, 2);
		Line(cx + 18 * scale, cy - 26 * scale, cx + 96 * scale, cy + 28 * scale, m_iColAccent, 2);
		Line(cx - 96 * scale, cy + 28 * scale, cx - 32 * scale, cy + 36 * scale, m_iColAccent, 2);
		Line(cx + 96 * scale, cy + 28 * scale, cx + 32 * scale, cy + 36 * scale, m_iColAccent, 2);
		Line(cx - 32 * scale, cy + 36 * scale, cx - 54 * scale, cy + 72 * scale, m_iColAccent, 2);
		Line(cx + 32 * scale, cy + 36 * scale, cx + 54 * scale, cy + 72 * scale, m_iColAccent, 2);
		Line(cx - 54 * scale, cy + 72 * scale, cx + 54 * scale, cy + 72 * scale, m_iColFrame, 1);

		// Internal weapons bays (STA 4/5 left, STA 7/8 right)
		int bayCol = SelCol(baysOpen, m_iColWarn, m_iColGood);
		Rect(cx - 22 * scale, cy - 14 * scale, cx - 5 * scale, cy + 22 * scale, SelCol(armed, 0xFF3A1010, 0xFF0E2414));
		Box(cx - 22 * scale, cy - 14 * scale, cx - 5 * scale, cy + 22 * scale, bayCol, 2);
		Rect(cx + 5 * scale, cy - 14 * scale, cx + 22 * scale, cy + 22 * scale, SelCol(armed, 0xFF3A1010, 0xFF0E2414));
		Box(cx + 5 * scale, cy - 14 * scale, cx + 22 * scale, cy + 22 * scale, bayCol, 2);

		// External wing pylon indicators (amber when external stores/RCS present)
		int extCol = SelCol(extRcs > 0.01, m_iColWarn, m_iColDim);
		Box(cx - 56 * scale, cy + 20 * scale, cx - 44 * scale, cy + 40 * scale, extCol, 2);
		Box(cx + 44 * scale, cy + 20 * scale, cx + 56 * scale, cy + 40 * scale, extCol, 2);
		Box(cx - 82 * scale, cy + 24 * scale, cx - 72 * scale, cy + 42 * scale, extCol, 1);
		Box(cx + 72 * scale, cy + 24 * scale, cx + 82 * scale, cy + 42 * scale, extCol, 1);

		if (hasTanks)
		{
			Rect(cx - 38 * scale, cy + 12 * scale, cx - 28 * scale, cy + 38 * scale, m_iColAccent);
			Rect(cx + 28 * scale, cy + 12 * scale, cx + 38 * scale, cy + 38 * scale, m_iColAccent);
		}
		Text(cx, cy + 80 * scale, SelStr(baysOpen, "BAYS OPEN", "LO SIGNATURE BAYS CLSD"), 12, bayCol, 1);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawPortalSms(float x0, float y0, float x1, float y1)
	{
		bool compact = (y1 - y0) < 320.0;
		float lx = x0 + 14;
		float row = y0 + 10;
		bool armed = m_Flight.HasFlag(COC_F35_FlightComponent.F_MASTERARM);
		bool baysOpen = m_Flight.HasFlag(COC_F35_FlightComponent.F_BAYS);

		float extRcs = 0.0;
		if (m_Weapons)
		{
			float wmUnused = 0.0;
			float wdUnused = 0.0;
			m_Weapons.F35R_GetStoresMassDragAndRcs(wmUnused, wdUnused, extRcs);
		}
		F35R_DropTankComponent tanks = m_Flight.F35R_GetDropTanks();
		bool hasTanks = tanks && tanks.HasTanks();
		float tFuel = 0.0;
		string tName = "NONE";
		if (tanks)
		{
			tName = tanks.GetTankModeName();
			tFuel = tanks.GetExternalFuelKg();
		}

		if (compact)
		{
			row = y0 + 4;
			Text(lx, row, SelStr(armed, "MASTER ARM: ARMED", "MASTER ARM: SAFE"), 15, SelCol(armed, m_iColCrit, m_iColGood), 0);
			row += 20;
			if (m_Weapons)
			{
				Text(lx, row, "LD: " + m_Weapons.GetLoadoutName(), 13, m_iColLabel, 0);
				row += 17;
				Text(lx, row, "SEL: " + m_Weapons.GetSelectedName(), 15, m_iColAccent, 0);
				row += 19;
				Text(lx, row, string.Format("QTY: %1   25MM: %2", m_Weapons.GetSelectedCount(), Math.Max(m_Weapons.m_iRounds, 0)), 13, m_iColText, 0);
				row += 17;
				Text(lx, row, string.Format("RKTS: %1   FLRS: %2", Math.Max(m_Weapons.m_iRockets, 0), Math.Max(m_Weapons.m_iFlares, 0)), 13, m_iColText, 0);
				row += 17;
				Text(lx, row, string.Format("EXT RCS: +%1 m2", Math.Round(extRcs * 100.0) * 0.01), 13, SelCol(extRcs > 1.0, m_iColCrit, SelCol(extRcs > 0.01, m_iColWarn, m_iColGood)), 0);
				row += 17;
			}
			Text(lx, row, string.Format("TANKS: %1 (%2 KG)", tName, Math.Round(tFuel)), 12, SelCol(tFuel > 0, m_iColAccent, m_iColDim), 0);

			float bwC = (x1 - x0 - 24) / 3.0;
			Button(x0 + 8, y1 - 70, x0 + 8 + bwC - 4, y1 - 40, "LOADOUT", m_iColLabel, m_iColBtnBg, m_iColFrame, ACT_NEXT_LOADOUT, 0, "Cycle Real Loadout (GND)", 12);
			Button(x0 + 8 + bwC, y1 - 70, x0 + 8 + bwC * 2 - 4, y1 - 40, "TANKS", m_iColText, m_iColBtnBg, m_iColFrame, ACT_CYCLE_TANKS, 0, "Cycle Drop Tanks (GND)", 12);
			Button(x0 + 8 + bwC * 2, y1 - 70, x1 - 8, y1 - 40, "JETT TNK", SelCol(hasTanks, m_iColCrit, m_iColDim), 0xFF241010, m_iColFrame, ACT_JETT_TANKS, 0, "Jettison Drop Tanks", 12);
			Button(x0 + 8, y1 - 36, x0 + 8 + bwC - 4, y1 - 8, SelStr(armed, "ARM:ON", "ARM:OFF"), SelCol(armed, m_iColCrit, m_iColGood), 0xFF14181E, SelCol(armed, m_iColCrit, m_iColFrame), ACT_MASTER_ARM, 0, "Toggle Master Arm", 12);
			Button(x0 + 8 + bwC, y1 - 36, x0 + 8 + bwC * 2 - 4, y1 - 8, SelStr(baysOpen, "CLOSE BAY", "OPEN BAY"), m_iColText, m_iColBtnBg, m_iColFrame, ACT_TOGGLE_BAYS, 0, "Toggle Weapons Bays", 11);
			Button(x0 + 8 + bwC * 2, y1 - 36, x1 - 8, y1 - 8, "NEXT WPN", m_iColAccent, m_iColBtnBg, m_iColFrame, ACT_NEXT_WPN, 0, "Cycle Weapon Group", 12);
			return;
		}

		Text(lx, row, SelStr(armed, "MASTER ARM: ARMED", "MASTER ARM: SAFE"), 20, SelCol(armed, m_iColCrit, m_iColGood), 0);
		row += 28;
		if (m_Weapons)
		{
			Text(lx, row, "LD: " + m_Weapons.GetLoadoutName(), 14, m_iColLabel, 0);
			row += 22;
			Text(lx, row, "SEL: " + m_Weapons.GetSelectedName(), 19, m_iColAccent, 0);
			row += 26;
			Text(lx, row, string.Format("QTY: %1   25MM: %2   FLR: %3", m_Weapons.GetSelectedCount(), Math.Max(m_Weapons.m_iRounds, 0), Math.Max(m_Weapons.m_iFlares, 0)), 15, m_iColText, 0);
			row += 22;
			Text(lx, row, string.Format("EXT RCS: +%1 m2   TANKS: %2 (%3 KG)", Math.Round(extRcs * 100.0) * 0.01, tName, Math.Round(tFuel)), 14, SelCol(extRcs > 1.0, m_iColCrit, SelCol(extRcs > 0.01, m_iColWarn, m_iColGood)), 0);
		}
		else
		{
			Text(lx, row, "NO WEAPONS BUS", 19, m_iColWarn, 0);
		}

		// Planform weapons bay & pylon schematic
		DrawSmsPlanform((x0 + x1) * 0.5, (y0 + 135 + y1 - 108) * 0.5, 1.08, baysOpen, armed, hasTanks, extRcs);

		float r2y1 = y1 - 56;
		float r2y0 = r2y1 - 36;
		float bw = (x1 - x0 - 24) / 3.0;
		Button(x0 + 8, r2y0, x0 + 8 + bw - 4, r2y1, "LOADOUT", m_iColLabel, m_iColBtnBg, m_iColFrame, ACT_NEXT_LOADOUT, 0, "Cycle Real Loadout (GND)", 13);
		Button(x0 + 8 + bw, r2y0, x0 + 8 + bw * 2 - 4, r2y1, "TANKS", m_iColText, m_iColBtnBg, m_iColFrame, ACT_CYCLE_TANKS, 0, "Cycle Drop Tanks (GND)", 13);
		Button(x0 + 8 + bw * 2, r2y0, x1 - 8, r2y1, "JETT TNK", SelCol(hasTanks, m_iColCrit, m_iColDim), 0xFF241010, m_iColFrame, ACT_JETT_TANKS, 0, "Jettison Drop Tanks", 13);

		float by1 = y1 - 12;
		float by0 = by1 - 38;
		Button(x0 + 8, by0, x0 + 8 + bw - 4, by1, SelStr(armed, "ARM:ON", "ARM:OFF"), SelCol(armed, m_iColCrit, m_iColGood), 0xFF14181E, SelCol(armed, m_iColCrit, m_iColFrame), ACT_MASTER_ARM, 0, "Toggle Master Arm", 14);
		Button(x0 + 8 + bw, by0, x0 + 8 + bw * 2 - 4, by1, SelStr(baysOpen, "CLOSE BAY", "OPEN BAY"), m_iColText, m_iColBtnBg, m_iColFrame, ACT_TOGGLE_BAYS, 0, "Toggle Weapons Bays", 13);
		Button(x0 + 8 + bw * 2, by0, x1 - 8, by1, "NEXT WPN", m_iColAccent, m_iColBtnBg, m_iColFrame, ACT_NEXT_WPN, 0, "Cycle Weapon Group", 14);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawPortalEots(float x0, float y0, float x1, float y1, F35R_SystemsManagerComponent sys)
	{
		bool compact = (y1 - y0) < 320.0;
		bool opr = sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_EOTS_OPR);
		bool laseCmd = sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_EOTS_LASE);

		F35R_EotsLaserComponent eots = m_Flight.F35R_GetEots();
		string spotTxt = "NO LASER";
		int spotCol = m_iColDim;
		string palName = "WHOT";
		string zoomLbl = "WID";
		string trkLbl = "SNW";
		float aimKm = 0.0;
		bool selfLase = false;
		if (eots)
		{
			palName = eots.GetThermalPaletteName();
			zoomLbl = eots.GetZoomLabel();
			trkLbl = eots.GetTrackModeName();
			aimKm = Math.Round(eots.GetAimRangeM() * 0.01) * 0.1;
			selfLase = eots.IsSelfLasing();
			if (selfLase)
			{
				spotTxt = string.Format("SELF LSR %1 M", Math.Round(eots.GetLaserSpotRangeM()));
				spotCol = m_iColCrit;
			}
			else if (eots.HasLaserSpot())
			{
				spotTxt = string.Format("BUDDY LSR %1 M", Math.Round(eots.GetLaserSpotRangeM()));
				spotCol = m_iColGood;
			}
		}

		Text(x0 + 10, y0 + 5, string.Format("EOTS %1  %2  %3  %4", palName, zoomLbl, trkLbl, sys.GetLaserCode()), 13, SelCol(opr, m_iColAccent, m_iColWarn), 0);
		Text(x1 - 10, y0 + 5, string.Format("RNG %1KM", aimKm), 13, m_iColLabel, 2);

		float vx0 = x0 + 8;
		float vx1 = x1 - 8;
		float vy0 = y0 + 26;
		float vy1 = y1 - 102;
		if (compact)
			vy1 = y1 - 84;
		float vcx = (vx0 + vx1) * 0.5;
		float vcy = (vy0 + vy1) * 0.5;

		if (!m_bEotsFeedVisible)
		{
			Rect(vx0, vy0, vx1, vy1, 0xFF060E12);
			Text(vcx, vcy - 12, SelStr(opr, "EOTS VIDEO INIT...", "EOTS STANDBY"), 16, SelCol(opr, m_iColLabel, m_iColDim), 1);
		}
		Box(vx0, vy0, vx1, vy1, SelCol(selfLase, m_iColCrit, m_iColFrame), 2);

		int symCol = SelCol(selfLase, m_iColCrit, m_iColGood);
		Line(vcx - 32, vcy, vcx - 9, vcy, symCol, 1.8);
		Line(vcx + 9, vcy, vcx + 32, vcy, symCol, 1.8);
		Line(vcx, vcy - 28, vcx, vcy - 9, symCol, 1.8);
		Line(vcx, vcy + 9, vcx, vcy + 28, symCol, 1.8);
		if (eots && (eots.HasLaserSpot() || selfLase))
			Box(vcx - 14, vcy - 14, vcx + 14, vcy + 14, symCol, 2.0);
		Text(vcx, vy1 - 20, spotTxt, 12, spotCol, 1);

		if (compact)
		{
			float bwC = (x1 - x0 - 28) / 4.0;
			Button(x0 + 8, y1 - 76, x0 + 8 + bwC - 3, y1 - 44, "ZM:" + zoomLbl, m_iColText, m_iColBtnBg, m_iColFrame, ACT_EOTS_ZOOM, 0, "Cycle EOTS Zoom", 12);
			Button(x0 + 8 + bwC, y1 - 76, x0 + 8 + bwC * 2 - 3, y1 - 44, trkLbl, m_iColAccent, m_iColBtnBg, m_iColFrame, ACT_EOTS_STAB, 0, "Toggle Area Stab", 12);
			Button(x0 + 8 + bwC * 2, y1 - 76, x0 + 8 + bwC * 3 - 3, y1 - 44, "D3+", m_iColText, m_iColBtnBg, m_iColFrame, ACT_LASER_STEP, 3, "Step Laser Digit 3", 12);
			Button(x0 + 8 + bwC * 3, y1 - 76, x1 - 8, y1 - 44, "D4+", m_iColText, m_iColBtnBg, m_iColFrame, ACT_LASER_STEP, 4, "Step Laser Digit 4", 12);

			float bwC2 = (x1 - x0 - 24) / 3.0;
			Button(x0 + 8, y1 - 38, x0 + 8 + bwC2 - 3, y1 - 6, SelStr(laseCmd, "LASE:ON", "LASE:OFF"), SelCol(laseCmd, m_iColCrit, m_iColText), SelCol(laseCmd, 0xFF3A1010, m_iColBtnBg), SelCol(laseCmd, m_iColCrit, m_iColFrame), ACT_TOGGLE_SYS, F35R_SystemsManagerComponent.SYS_EOTS_LASE, "Toggle Self-Lasing", 12);
			Button(x0 + 8 + bwC2, y1 - 38, x0 + 8 + bwC2 * 2 - 3, y1 - 6, "PAL:" + palName, m_iColAccent, m_iColBtnBg, m_iColFrame, ACT_EOTS_PALETTE, 0, "Cycle Thermal Palette", 12);
			Button(x0 + 8 + bwC2 * 2, y1 - 38, x1 - 8, y1 - 6, SelStr(opr, "STBY", "OPR"), SelCol(opr, m_iColGood, m_iColText), m_iColBtnBg, m_iColFrame, ACT_TOGGLE_SYS, F35R_SystemsManagerComponent.SYS_EOTS_OPR, "Toggle EOTS FLIR", 12);
			return;
		}

		float bw1 = (x1 - x0 - 32) / 5.0;
		float r1y0 = y1 - 92;
		float r1y1 = y1 - 54;
		Button(x0 + 10, r1y0, x0 + 10 + bw1 - 3, r1y1, "ZM:" + zoomLbl, m_iColText, m_iColBtnBg, m_iColFrame, ACT_EOTS_ZOOM, 0, "Cycle EOTS Zoom", 13);
		Button(x0 + 10 + bw1, r1y0, x0 + 10 + bw1 * 2 - 3, r1y1, trkLbl, m_iColAccent, m_iColBtnBg, m_iColFrame, ACT_EOTS_STAB, 0, "Toggle Area Stab", 13);
		Button(x0 + 10 + bw1 * 2, r1y0, x0 + 10 + bw1 * 3 - 3, r1y1, "D2+", m_iColText, m_iColBtnBg, m_iColFrame, ACT_LASER_STEP, 2, "Step Laser Digit 2", 13);
		Button(x0 + 10 + bw1 * 3, r1y0, x0 + 10 + bw1 * 4 - 3, r1y1, "D3+", m_iColText, m_iColBtnBg, m_iColFrame, ACT_LASER_STEP, 3, "Step Laser Digit 3", 13);
		Button(x0 + 10 + bw1 * 4, r1y0, x1 - 10, r1y1, "D4+", m_iColText, m_iColBtnBg, m_iColFrame, ACT_LASER_STEP, 4, "Step Laser Digit 4", 13);

		float bw2 = (x1 - x0 - 28) / 3.0;
		Button(x0 + 10, y1 - 46, x0 + 10 + bw2 - 4, y1 - 10, SelStr(laseCmd, "LASE: ON", "LASE: OFF"), SelCol(laseCmd, m_iColCrit, m_iColText), SelCol(laseCmd, 0xFF3A1010, m_iColBtnBg), SelCol(laseCmd, m_iColCrit, m_iColFrame), ACT_TOGGLE_SYS, F35R_SystemsManagerComponent.SYS_EOTS_LASE, "Toggle Self-Lasing", 14);
		Button(x0 + 10 + bw2, y1 - 46, x0 + 10 + bw2 * 2 - 4, y1 - 10, "PAL: " + palName, m_iColAccent, m_iColBtnBg, m_iColFrame, ACT_EOTS_PALETTE, 0, "Cycle Thermal Palette", 14);
		Button(x0 + 10 + bw2 * 2, y1 - 46, x1 - 10, y1 - 10, SelStr(opr, "EOTS -> STBY", "EOTS -> OPR"), SelCol(opr, m_iColGood, m_iColText), m_iColBtnBg, m_iColFrame, ACT_TOGGLE_SYS, F35R_SystemsManagerComponent.SYS_EOTS_OPR, "Toggle EOTS FLIR", 14);
	}

	//------------------------------------------------------------------------------------------------
	//! Combined CNI (TACAN / Steerpoint / Laser / MADL) portal.
	protected void DrawPortalNav(float x0, float y0, float x1, float y1, F35R_SystemsManagerComponent sys)
	{
		bool compact = (y1 - y0) < 320.0;
		float cx = (x0 + x1) * 0.5;
		int wpt = sys.GetSteerpointIndex();
		string wLabel = string.Format("STEERPOINT: %1", wpt);
		if (wpt == 0)
			wLabel = "STEERPOINT: 0 (HOME)";

		int band = TACAN_EBand.X;
		if (sys.IsTacanBandY())
			band = TACAN_EBand.Y;
		IEntity owner = m_Flight.GetOwner();
		TACAN_Station st = TACAN_BeaconManager.FindStation(sys.GetTacanChannel(), band, false, owner.GetOrigin(), owner);
		string stTxt = "TACAN: NO SIGNAL";
		int stCol = m_iColDim;
		if (st && st.IsTransmitting())
		{
			vector stPos = st.GetPosition();
			float brg = TACAN_Utils.GetBearingDeg(owner.GetOrigin(), stPos);
			float dmeNm = vector.Distance(owner.GetOrigin(), stPos) / TACAN_Utils.METERS_PER_NM;
			stTxt = string.Format("ID:%1  BRG %2  DME %3 NM", st.m_sIdent, Math.Round(brg), Math.Round(dmeNm * 10.0) * 0.1);
			stCol = m_iColAccent;
		}

		int madlN = 0;
		F35R_SensorSuiteComponent sensN = m_Flight.F35R_GetSensors();
		if (sensN && sensN.GetMadlTracks())
			madlN = sensN.GetMadlTracks().Count();

		string cniHdr = string.Format("CNI  TCN:%1  LSR:%2  MADL:%3", sys.GetTacanString(), sys.GetLaserCode(), madlN);
		if (compact)
		{
			Text(cx, y0 + 5, cniHdr, 13, m_iColLabel, 1);
			Text(cx, y0 + 24, "TCN: " + sys.GetTacanString(), 22, m_iColGood, 1);

			float bwC = (x1 - x0 - 24) / 5.0;
			Button(x0 + 8, y0 + 54, x0 + 8 + bwC - 2, y0 + 84, "-10", m_iColText, m_iColBtnBg, m_iColFrame, ACT_TACAN_CH, -10, "TACAN -10 CH", 12);
			Button(x0 + 8 + bwC, y0 + 54, x0 + 8 + bwC * 2 - 2, y0 + 84, "-1", m_iColText, m_iColBtnBg, m_iColFrame, ACT_TACAN_CH, -1, "TACAN -1 CH", 12);
			Button(x0 + 8 + bwC * 2, y0 + 54, x0 + 8 + bwC * 3 - 2, y0 + 84, "+1", m_iColText, m_iColBtnBg, m_iColFrame, ACT_TACAN_CH, 1, "TACAN +1 CH", 12);
			Button(x0 + 8 + bwC * 3, y0 + 54, x0 + 8 + bwC * 4 - 2, y0 + 84, "+10", m_iColText, m_iColBtnBg, m_iColFrame, ACT_TACAN_CH, 10, "TACAN +10 CH", 12);
			Button(x0 + 8 + bwC * 4, y0 + 54, x1 - 8, y0 + 84, "X/Y", m_iColAccent, m_iColBtnBg, m_iColFrame, ACT_TACAN_BAND, 0, "Toggle TACAN Band X/Y", 12);

			Text(cx, y0 + 96, wLabel, 16, m_iColText, 1);
			Text(cx, y0 + 120, stTxt, 14, stCol, 1);
			Button(x0 + 16, y1 - 40, cx - 6, y1 - 8, "WPT -", m_iColText, m_iColBtnBg, m_iColFrame, ACT_WPT_DELTA, -1, "Prev Steerpoint", 13);
			Button(cx + 6, y1 - 40, x1 - 16, y1 - 8, "WPT +", m_iColText, m_iColBtnBg, m_iColFrame, ACT_WPT_DELTA, 1, "Next Steerpoint", 13);
			return;
		}

		Text(cx, y0 + 12, "NAV / CNI: TACAN / LASER / MADL", 18, m_iColLabel, 1);
		Text(cx, y0 + 46, "TCN: " + sys.GetTacanString(), 32, m_iColGood, 1);

		float by0 = y0 + 98;
		float by1 = by0 + 36;
		float bw = (x1 - x0 - 24) / 5.0;
		Button(x0 + 8, by0, x0 + 8 + bw - 2, by1, "-10", m_iColText, m_iColBtnBg, m_iColFrame, ACT_TACAN_CH, -10, "TACAN -10 CH", 14);
		Button(x0 + 8 + bw, by0, x0 + 8 + bw * 2 - 2, by1, "-1", m_iColText, m_iColBtnBg, m_iColFrame, ACT_TACAN_CH, -1, "TACAN -1 CH", 14);
		Button(x0 + 8 + bw * 2, by0, x0 + 8 + bw * 3 - 2, by1, "+1", m_iColText, m_iColBtnBg, m_iColFrame, ACT_TACAN_CH, 1, "TACAN +1 CH", 14);
		Button(x0 + 8 + bw * 3, by0, x0 + 8 + bw * 4 - 2, by1, "+10", m_iColText, m_iColBtnBg, m_iColFrame, ACT_TACAN_CH, 10, "TACAN +10 CH", 14);
		Button(x0 + 8 + bw * 4, by0, x1 - 8, by1, "X/Y", m_iColAccent, m_iColBtnBg, m_iColFrame, ACT_TACAN_BAND, 0, "Toggle TACAN Band X/Y", 14);

		Text(cx, y0 + 150, string.Format("LASER CODE: %1   MADL: %2 TRK", sys.GetLaserCode(), madlN), 17, m_iColAccent, 1);

		string busLbl = "BUS: --";
		int busCol = m_iColDim;
		F35R_ElectricalBusComponent busNav = m_Flight.F35R_GetBus();
		if (busNav)
		{
			busLbl = "BUS: " + busNav.GetPowerStateLabel();
			busCol = SelCol(busNav.IsEmergencyPowerActive(), m_iColWarn, m_iColGood);
		}
		if (y1 - y0 > 300.0)
			Text(cx, y0 + 246, string.Format("%1   FWS VOL %2%%", busLbl, Math.Round(FWS_Volume.Get() * 100.0)), 15, busCol, 1);
		Text(cx, y0 + 182, wLabel, 20, m_iColText, 1);
		Text(cx, y0 + 216, stTxt, 16, stCol, 1);

		Button(x0 + 20, y1 - 50, cx - 8, y1 - 12, "WPT -", m_iColText, m_iColBtnBg, m_iColFrame, ACT_WPT_DELTA, -1, "Prev Steerpoint", 15);
		Button(cx + 8, y1 - 50, x1 - 20, y1 - 12, "WPT +", m_iColText, m_iColBtnBg, m_iColFrame, ACT_WPT_DELTA, 1, "Next Steerpoint", 15);
	}

	//------------------------------------------------------------------------------------------------
	//! Vector Artificial Horizon, Pitch Ladder & Bank Indicator inside EFI portal.
	protected void DrawEfiHorizon(float hx0, float hy0, float hx1, float hy1, float pitchDeg, float rollDeg)
	{
		float cx = (hx0 + hx1) * 0.5;
		float cy = (hy0 + hy1) * 0.5;
		float halfH = (hy1 - hy0) * 0.5;
		float halfW = (hx1 - hx0) * 0.5;
		float hy = Math.Clamp(cy + pitchDeg * 2.2, hy0 + 8, hy1 - 8);

		Rect(hx0, hy0, hx1, hy, 0xFF0A2842);
		Rect(hx0, hy, hx1, hy1, 0xFF281C0E);
		Line(hx0, hy, hx1, hy, m_iColText, 2);

		// Pitch ladder bars (-10, +10, -20, +20 deg)
		for (int p = -20; p <= 20; p += 10)
		{
			if (p == 0)
				continue;
			float py = cy + (pitchDeg - p) * 2.2;
			if (py > hy0 + 10 && py < hy1 - 10)
			{
				float lw = 34.0;
				if (p == -20 || p == 20)
					lw = 48.0;
				Line(cx - lw, py, cx - 10, py, m_iColGood, 1.5);
				Line(cx + 10, py, cx + lw, py, m_iColGood, 1.5);
			}
		}

		// Aircraft waterline symbol
		Line(cx - 28, cy, cx - 8, cy, m_iColWarn, 2.2);
		Line(cx + 8, cy, cx + 28, cy, m_iColWarn, 2.2);
		Line(cx, cy - 3, cx, cy + 3, m_iColWarn, 2.2);

		// Bank marker along top edge
		float bx = Math.Clamp(cx + rollDeg * 1.4, hx0 + 16, hx1 - 16);
		Line(bx, hy0 + 4, bx - 5, hy0 + 13, m_iColAccent, 2);
		Line(bx, hy0 + 4, bx + 5, hy0 + 13, m_iColAccent, 2);
		Line(cx - Math.Min(halfW * 0.5, 60), hy0 + 2, cx + Math.Min(halfW * 0.5, 60), hy0 + 2, m_iColFrame, 1);
		Box(hx0, hy0, hx1, hy1, m_iColFrame, 2);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawPortalEfi(float x0, float y0, float x1, float y1)
	{
		IEntity owner = m_Flight.GetOwner();
		vector angles = owner.GetYawPitchRoll();
		float pitchDeg = angles[1];
		float rollDeg = angles[2];

		float hH = Math.Min(138.0, (y1 - y0) * 0.44);
		DrawEfiHorizon(x0 + 12, y0 + 8, x1 - 12, y0 + 8 + hH, pitchDeg, rollDeg);

		float lx = x0 + 14;
		float mx = (x0 + x1) * 0.5 + 8;
		float row = y0 + hH + 16;
		F35R_FlightModelComponent fm = m_Flight.F35R_GetFlightModel();
		float mach = 0;
		float kcas = 0;
		float ktas = 0;
		float gLim = 7.0;
		float oatC = 15.0;
		float qnhHpa = 1013.25;
		float pAltFt = 0;
		float dAltFt = 0;
		float psMs = 0;
		float wKts = 0;
		float wDir = 0;
		if (fm)
		{
			mach = fm.GetMach();
			kcas = fm.GetCasKts();
			ktas = fm.GetTasKts();
			gLim = fm.GetActiveGLimit();
			oatC = fm.GetOatC();
			qnhHpa = fm.GetQnhHpa();
			pAltFt = fm.GetPressureAltFt();
			dAltFt = fm.GetDensityAltFt();
			psMs = fm.GetSpecificExcessPower();
			wKts = fm.GetWindKts();
			wDir = fm.GetWindDirDeg();
		}

		float aoaDeg = m_Flight.m_fAoA * Math.RAD2DEG;
		Text(lx, row, string.Format("M %1   CAS %2   TAS %3", Math.Round(mach * 100.0) * 0.01, Math.Round(kcas), Math.Round(ktas)), 15, m_iColAccent, 0);
		row += 22;
		Text(lx, row, string.Format("G: %1/+%2", Math.Round(m_Flight.m_fG * 10.0) * 0.1, Math.Round(gLim * 10.0) * 0.1), 15, SelCol(Math.AbsFloat(m_Flight.m_fG) > gLim * 0.9, m_iColWarn, m_iColText), 0);
		Text(mx, row, string.Format("Ps: %1 m/s", Math.Round(psMs)), 15, SelCol(psMs >= 0.0, m_iColGood, m_iColWarn), 0);
		row += 22;
		Text(lx, row, string.Format("AOA: %1 DEG", Math.Round(aoaDeg * 10.0) * 0.1), 15, SelCol(Math.AbsFloat(aoaDeg) > 35, m_iColWarn, m_iColGood), 0);
		while (wDir < 0.0) wDir += 360.0;
		while (wDir >= 360.0) wDir -= 360.0;
		Text(mx, row, string.Format("WND: %1/%2", Math.Round(wDir), Math.Round(wKts)), 14, m_iColDim, 0);
		row += 22;
		Text(lx, row, string.Format("ALT %1 FT   OAT %2C   QNH %3", Math.Round(owner.GetOrigin()[1] * 3.28084), Math.Round(oatC * 10.0) * 0.1, Math.Round(qnhHpa * 10.0) * 0.1), 14, m_iColLabel, 0);
		row += 20;
		Text(lx, row, string.Format("PA %1 FT   DA %2 FT", Math.Round(pAltFt), Math.Round(dAltFt)), 14, SelCol(dAltFt > pAltFt + 1500.0, m_iColWarn, m_iColAccent), 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawPortalBit(float x0, float y0, float x1, float y1, F35R_SystemsManagerComponent sys)
	{
		float lx = x0 + 14;
		float rx = x1 - 14;
		float row = y0 + 14;
		bool testing = sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_BIT_ACTIVE);

		Text(lx, row, SelStr(testing, "BIT RUNNING...", "BUILT-IN TEST STATUS"), 18, SelCol(testing, m_iColAccent, m_iColLabel), 0);
		row += 30;

		string statusOk = SelStr(testing, "TST", "GO");
		int okCol = SelCol(testing, m_iColAccent, m_iColGood);

		Text(lx, row, "ELEC 270V", 16, m_iColText, 0);
		Text(rx, row, SelStr(sys.GetBattSoc() >= 35, statusOk, "DEGR"), 16, SelCol(sys.GetBattSoc() >= 35, okCol, m_iColWarn), 2);
		row += 24;
		Text(lx, row, "HYD A/B", 16, m_iColText, 0);
		Text(rx, row, SelStr(sys.GetHydAPsi() >= 2200, statusOk, "LOW"), 16, SelCol(sys.GetHydAPsi() >= 2200, okCol, m_iColWarn), 2);
		row += 24;
		Text(lx, row, "ECS / PAO", 16, m_iColText, 0);
		Text(rx, row, SelStr(sys.GetPaoCoolantC() <= 72, statusOk, "HOT"), 16, SelCol(sys.GetPaoCoolantC() <= 72, okCol, m_iColCrit), 2);
		row += 24;
		Text(lx, row, "F135 FADEC", 16, m_iColText, 0);
		Text(rx, row, SelStr(m_Flight.IsDestroyed(), "FAIL", statusOk), 16, SelCol(m_Flight.IsDestroyed(), m_iColCrit, okCol), 2);
		row += 24;
		Text(lx, row, "RADAR AESA", 16, m_iColText, 0);
		Text(rx, row, SelStr(sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_RADAR_OPR), "OPR", "STBY"), 16, SelCol(sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_RADAR_OPR), m_iColGood, m_iColDim), 2);
		row += 24;
		Text(lx, row, "EOTS / LSR", 16, m_iColText, 0);
		Text(rx, row, SelStr(sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_EOTS_OPR), "OPR", "STBY"), 16, SelCol(sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_EOTS_OPR), m_iColGood, m_iColDim), 2);

		Button(x0 + 18, y1 - 46, x1 - 18, y1 - 10, SelStr(testing, "RUNNING...", "INITIATE BIT"), SelCol(testing, m_iColAccent, m_iColText), m_iColBtnBg, m_iColFrame, ACT_TOGGLE_SYS, F35R_SystemsManagerComponent.SYS_BIT_ACTIVE, "Run Systems BIT", 15);
	}

	//------------------------------------------------------------------------------------------------
	// Public Touch & High-G Fallback API
	//------------------------------------------------------------------------------------------------
	bool HasHoveredHotspot()
	{
		return m_bCursorValid && m_iHoveredIdx >= 0 && m_iHoveredIdx < m_aHotspots.Count();
	}

	string GetHoveredLabel()
	{
		if (!HasHoveredHotspot())
			return "";
		return m_aHotspots[m_iHoveredIdx].label;
	}

	//------------------------------------------------------------------------------------------------
	//! Session 2: mouse-cursor UV touch entry point. `u,v` are normalized 0..1 on the PCD quad
	//! (derived from the exported Blender corner manifest), so 1:1 clicking matches the rendered UI.
	void SetCursorUV(float u, float v)
	{
		m_bCursorValid = u >= 0.0 && u <= 1.0 && v >= 0.0 && v <= 1.0;
		m_iHoveredIdx = -1;
		if (!m_bCursorValid)
			return;

		m_fCursorX = u * W;
		m_fCursorY = v * H;
		for (int i = m_aHotspots.Count() - 1; i >= 0; i--)
		{
			if (m_aHotspots[i].Contains(m_fCursorX, m_fCursorY))
			{
				m_iHoveredIdx = i;
				break;
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Session 2: tap PCD at normalized UV; secondary (right-click) reverses range steps.
	bool TriggerTouchAt(float u, float v, bool secondary)
	{
		SetCursorUV(u, v);
		if (!HasHoveredHotspot() || !m_Flight)
			return false;

		if (secondary && m_aHotspots[m_iHoveredIdx].actionId == ACT_RANGE_DELTA)
		{
			F35R_SystemsManagerComponent sysR = m_Flight.F35R_GetSystems();
			s_iRange = Math.ClampInt(s_iRange - m_aHotspots[m_iHoveredIdx].param, 0, 4);
			m_iLastActId = m_aHotspots[m_iHoveredIdx].actionId;
			m_fPressFlashT = 0.16;
			m_fDrawTimer = 0;
			return true;
		}

		TriggerHoveredTouch();
		return true;
	}

	string GetLayoutName()
	{
		return LayoutShortName();
	}

	string GetBrightnessName()
	{
		return BrightShortName();
	}

	void CycleLayoutMode()
	{
		m_iLayoutMode = (m_iLayoutMode + 1) % 3;
		m_fDrawTimer = 0;
	}

	void SetBrightnessMode(int mode)
	{
		m_iBrightMode = Math.ClampInt(mode, 0, 2);
		m_fDrawTimer = 0;
	}

	void StepBrightnessMode(int step)
	{
		m_iBrightMode = (m_iBrightMode + step + 3) % 3;
		m_fDrawTimer = 0;
	}

	void CycleBrightnessMode()
	{
		m_iBrightMode = (m_iBrightMode + 1) % 3;
		m_fDrawTimer = 0;
	}

	void QuickAckOrBigView()
	{
		if (!m_Flight)
			return;
		F35R_SystemsManagerComponent sys = m_Flight.F35R_GetSystems();
		if (sys && sys.HasUnackedCaution())
			sys.RequestAckCaution();
		else
			s_bBig = !s_bBig;
		m_fDrawTimer = 0;
	}

	void TriggerHoveredTouch()
	{
		if (!HasHoveredHotspot() || !m_Flight)
			return;

		F35R_SystemsManagerComponent sys = m_Flight.F35R_GetSystems();
		if (!sys)
			return;

		F35R_PcdHotspot hs = m_aHotspots[m_iHoveredIdx];
		m_iLastActId = hs.actionId;
		m_iLastActParam = hs.param;
		m_fPressFlashT = 0.16;

		switch (hs.actionId)
		{
			case ACT_SET_PORTAL:
				int pIdx = (hs.param >> 4) & 3;
				int pg = hs.param & 0xF;
				m_aPortalPage[pIdx] = pg;
				m_fDrawTimer = 0;
				break;
			case ACT_RANGE_DELTA:
				s_iRange = Math.ClampInt(s_iRange + hs.param, 0, 4);
				m_fTerrainTimer = 0;
				m_fDrawTimer = 0;
				break;
			case ACT_TOGGLE_SYS:
				sys.RequestToggleSysFlag(hs.param);
				m_fDrawTimer = 0;
				break;
			case ACT_MASTER_ARM:
				m_Flight.RequestToggle(COC_F35_FlightComponent.F_MASTERARM);
				m_fDrawTimer = 0;
				break;
			case ACT_TOGGLE_BAYS:
				m_Flight.RequestToggle(COC_F35_FlightComponent.F_BAYS);
				m_fDrawTimer = 0;
				break;
			case ACT_NEXT_WPN:
				if (m_Weapons)
					m_Weapons.F35R_CycleWeapon();
				m_fDrawTimer = 0;
				break;
			case ACT_ACK_CAUT:
				sys.RequestAckCaution();
				m_fDrawTimer = 0;
				break;
			case ACT_BIG_VIEW:
				s_bBig = !s_bBig;
				m_fDrawTimer = 0;
				break;
			case ACT_BINGO_DELTA:
				sys.RequestAdjustBingo(hs.param);
				m_fDrawTimer = 0;
				break;
			case ACT_LASER_STEP:
				sys.RequestStepLaserDigit(hs.param);
				m_fDrawTimer = 0;
				break;
			case ACT_TACAN_CH:
				sys.RequestAdjustTacan(hs.param, false);
				m_fDrawTimer = 0;
				break;
			case ACT_TACAN_BAND:
				sys.RequestAdjustTacan(0, true);
				m_fDrawTimer = 0;
				break;
			case ACT_WPT_DELTA:
				sys.RequestCycleSteerpoint(hs.param);
				m_fDrawTimer = 0;
				break;
			case ACT_EOTS_PALETTE:
				F35R_EotsLaserComponent eots = m_Flight.F35R_GetEots();
				if (eots)
					eots.CycleThermalPalette();
				m_fDrawTimer = 0;
				break;
			case ACT_EOTS_ZOOM:
				F35R_EotsLaserComponent eotsZ = m_Flight.F35R_GetEots();
				if (eotsZ)
					eotsZ.CycleZoom();
				m_fDrawTimer = 0;
				break;
			case ACT_EOTS_STAB:
				F35R_EotsLaserComponent eotsS = m_Flight.F35R_GetEots();
				if (eotsS)
					eotsS.ToggleAreaStab();
				m_fDrawTimer = 0;
				break;
			case ACT_NEXT_LOADOUT:
				if (m_Weapons)
					m_Weapons.F35R_RequestNextLoadout();
				m_fDrawTimer = 0;
				break;
			case ACT_CYCLE_TANKS:
				F35R_DropTankComponent tanksC = m_Flight.F35R_GetDropTanks();
				if (tanksC)
					tanksC.RequestCycleTankMode();
				m_fDrawTimer = 0;
				break;
			case ACT_JETT_TANKS:
				F35R_DropTankComponent tanksJ = m_Flight.F35R_GetDropTanks();
				if (tanksJ)
					tanksJ.RequestJettisonTanks();
				m_fDrawTimer = 0;
				break;
			case ACT_CYCLE_LAYOUT:
				CycleLayoutMode();
				break;
			case ACT_CYCLE_BRIGHT:
				CycleBrightnessMode();
				break;
		}
	}
}
