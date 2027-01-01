//------------------------------------------------------------------------------------------------
//! Interactive 20x8-inch (2.56:1) F-35B Panoramic Cockpit Display (PCD) bound directly to F35_EFM.
//!
//! Features:
//!   - Layout-backed (`F35R_PCD_Overlay.layout`) via CreateWidgets + FindAnyWidget.
//!   - Dual output: 3D cockpit quad (RTTextureWidget "$rendertarget" on COC_F35_PCD.emat) AND
//!     toggleable 2D Expanded Popup (Alt+P or [EXP] FAB button).
//!   - ZERO per-frame heap allocations: fixed pre-allocated Line/Text draw command pools and
//!     fixed 64-entry F35R_PcdHotspot pool.
//!   - Configurable multi-portal layout (4-PORTAL / 2-HALF) with 7 live clickable pages:
//!     EFI, ENG/STOVL, FUEL (5-tank), FCS/HYD, TSD, SMS (11-station), CAS/CHK.
//------------------------------------------------------------------------------------------------
class F35R_PcdHotspot
{
	float x0;
	float y0;
	float x1;
	float y1;
	int cmdId;
	int param;
}

class F35R_TouchscreenPCD
{
	static const float W = 1600.0;
	static const float H = 624.0;
	static const ResourceName LAYOUT_PATH = "{6B3B3C9200F35CD3}UI/layouts/F35R/F35R_PCD_Overlay.layout";
	static const ResourceName MATERIAL = "{46FC5981CD12C5F2}Assets/Vehicles/COC_F35B/Data/COC_F35_PCD.emat";

	// Portal page IDs
	static const int PAGE_EFI = 0;
	static const int PAGE_ENG = 1;
	static const int PAGE_FUEL = 2;
	static const int PAGE_FCS = 3;
	static const int PAGE_TSD = 4;
	static const int PAGE_SMS = 5;
	static const int PAGE_CAS = 6;
	static const int PAGE_COUNT = 7;

	// Click command IDs
	static const int CMD_SET_PAGE = 1;
	static const int CMD_TOGGLE_LAYOUT = 2;
	static const int CMD_TOGGLE_BIG = 3;
	static const int CMD_TOGGLE_STOVL = 4;
	static const int CMD_BINGO_DEC = 5;
	static const int CMD_BINGO_INC = 6;
	static const int CMD_TOGGLE_DUMP = 7;
	static const int CMD_TOGGLE_HYD_ISOL = 8;
	static const int CMD_CYCLE_SPDBRK = 9;
	static const int CMD_TRIM_RESET = 10;
	static const int CMD_RNG_DEC = 11;
	static const int CMD_RNG_INC = 12;
	static const int CMD_TOGGLE_RADAR = 13;
	static const int CMD_TOGGLE_ARM = 14;
	static const int CMD_TOGGLE_BAYS = 15;
	static const int CMD_STEP_STA = 16;
	static const int CMD_CYCLE_TANKS = 17;
	static const int CMD_JETTISON = 18;
	static const int CMD_ACK_CAUT = 19;
	static const int CMD_SET_CHK_MODE = 20;
	static const int CMD_TOGGLE_CHK_ITEM = 21;
	static const int CMD_RESET_CHK = 22;

	static const int LINE_POOL = 220;
	static const int TEXT_POOL = 96;
	static const int HOTSPOT_POOL = 64;

	static const int C_BG = 0xFF050A0E;
	static const int C_FRAME = 0xFF284856;
	static const int C_TAB_BG = 0xFF0D202A;
	static const int C_LABEL = 0xFF38D8F2;
	static const int C_GREEN = 0xFF30F25C;
	static const int C_WHITE = 0xFFE8F2F0;
	static const int C_AMBER = 0xFFFFB424;
	static const int C_RED = 0xFFFF3434;
	static const int C_CYAN = 0xFF48E8FF;
	static const int C_DIM = 0xFF56686E;

	protected IEntity m_Owner;
	protected F35EFM_ControllerComponent m_Efm;
	protected F35R_SystemsManagerComponent m_Sys;
	protected F35R_ElectricalBusComponent m_Bus;
	protected F35R_DropTankComponent m_Tanks;
	protected F35R_SensorSuiteComponent m_Sensors;

	protected GenericEntity m_Screen;
	protected ref Resource m_MeshRes;
	protected RTTextureWidget m_wRT;
	protected Widget m_wRtLayout;
	protected CanvasWidget m_wRtCanvas;
	protected Widget m_wBezelVignette;
	protected Widget m_wFabBar;
	protected TextWidget m_wFabBus;
	protected TextWidget m_wFabArm;
	protected TextWidget m_wFabAlert;
	protected TextWidget m_wFabFuelGw;
	protected TextWidget m_wFabCni;
	protected TextWidget m_wFabMode;

	protected Widget m_wBigRoot;
	protected CanvasWidget m_wBigCanvas;
	protected bool m_bBigVisible;
	protected float m_fBigDebounce;

	// Pre-allocated zero-allocation pools
	protected ref array<ref CanvasWidgetCommand> m_aCmds = {};
	protected ref array<ref LineDrawCommand> m_aLines = {};
	protected ref array<ref TextDrawCommand> m_aTexts = {};
	protected ref array<ref F35R_PcdHotspot> m_aHotspots = {};
	protected int m_iLineUsed;
	protected int m_iTextUsed;
	protected int m_iHotspotUsed;

	// Multi-portal state
	protected int m_iLayoutMode;         // 0 = 4-Portal, 1 = 2-Half
	protected int m_aPortalPage[4];
	protected int m_iTsdRangeKm = 20;
	protected int m_iSelectedStation = 3;
	protected int m_iChkMode;            // 0 = COLD START, 1 = CTOL T/O, 2 = STOVL VL
	protected bool m_aChkDone[6];
	protected float m_fDrawTimer;
	protected float m_fBlink;
	protected bool m_bBuilt;

	//------------------------------------------------------------------------------------------------
	void F35R_TouchscreenPCD(
		IEntity owner,
		F35EFM_ControllerComponent efm,
		F35R_SystemsManagerComponent sys,
		F35R_ElectricalBusComponent bus
	)
	{
		m_Owner = owner;
		m_Efm = efm;
		m_Sys = sys;
		m_Bus = bus;
		if (m_Owner)
		{
			m_Tanks = F35R_DropTankComponent.Cast(m_Owner.FindComponent(F35R_DropTankComponent));
			m_Sensors = F35R_SensorSuiteComponent.Cast(m_Owner.FindComponent(F35R_SensorSuiteComponent));
		}

		m_aPortalPage[0] = PAGE_EFI;
		m_aPortalPage[1] = PAGE_ENG;
		m_aPortalPage[2] = PAGE_FUEL;
		m_aPortalPage[3] = PAGE_CAS;

		if (!System.IsConsoleApp() && m_Owner)
			BuildPCD();
	}

	//------------------------------------------------------------------------------------------------
	protected void BuildPCD()
	{
		if (m_bBuilt || System.IsConsoleApp())
			return;
		WorkspaceWidget ws = GetGame().GetWorkspace();
		if (!ws)
			return;

		// Pre-allocate draw command pools ONCE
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
		for (int k = 0; k < HOTSPOT_POOL; k++)
			m_aHotspots.Insert(new F35R_PcdHotspot());

		WidgetFlags passive = WidgetFlags.VISIBLE | WidgetFlags.IGNORE_CURSOR | WidgetFlags.NOFOCUS;

		// RenderTarget widget inside screen bounds so Enfusion never culls it
		m_wRT = RTTextureWidget.Cast(ws.CreateWidget(WidgetType.RTTextureWidgetTypeID, passive, new Color(1, 1, 1, 1), 0));
		if (m_wRT)
		{
			FrameSlot.SetAnchorMin(m_wRT, 0, 0);
			FrameSlot.SetAnchorMax(m_wRT, 0, 0);
			FrameSlot.SetSize(m_wRT, W, H);
			FrameSlot.SetPos(m_wRT, 0, 0);
			m_wRT.SetMaxFPS(15);

			m_wRtLayout = ws.CreateWidgets(LAYOUT_PATH, m_wRT);
			if (m_wRtLayout)
			{
				Widget namedRoot = m_wRtLayout.FindAnyWidget("PCD_Root");
				if (namedRoot)
					m_wRtLayout = namedRoot;

				m_wRtCanvas = CanvasWidget.Cast(m_wRtLayout.FindAnyWidget("PCD_Canvas"));
				m_wBezelVignette = m_wRtLayout.FindAnyWidget("PCD_BezelVignette");
				m_wFabBar = m_wRtLayout.FindAnyWidget("PCD_FabBar");
				m_wFabBus = TextWidget.Cast(m_wRtLayout.FindAnyWidget("PCD_FabBusText"));
				m_wFabArm = TextWidget.Cast(m_wRtLayout.FindAnyWidget("PCD_FabArmText"));
				m_wFabAlert = TextWidget.Cast(m_wRtLayout.FindAnyWidget("PCD_FabAlertText"));
				m_wFabFuelGw = TextWidget.Cast(m_wRtLayout.FindAnyWidget("PCD_FabFuelGwText"));
				m_wFabCni = TextWidget.Cast(m_wRtLayout.FindAnyWidget("PCD_FabCniText"));
				m_wFabMode = TextWidget.Cast(m_wRtLayout.FindAnyWidget("PCD_FabModeText"));

				if (m_wRtCanvas)
					m_wRtCanvas.SetDrawCommands(m_aCmds);
			}
		}

		// Optional 2D Expanded Popup (toggled via Alt+P or [EXP])
		m_wBigRoot = ws.CreateWidget(WidgetType.FrameWidgetTypeID, passive, new Color(1, 1, 1, 1), 48);
		if (m_wBigRoot)
		{
			FrameSlot.SetAnchorMin(m_wBigRoot, 0.5, 0.5);
			FrameSlot.SetAnchorMax(m_wBigRoot, 0.5, 0.5);
			FrameSlot.SetAlignment(m_wBigRoot, 0.5, 0.5);
			FrameSlot.SetSize(m_wBigRoot, 1120, 437);
			FrameSlot.SetPos(m_wBigRoot, 0, 120);
			m_wBigCanvas = CanvasWidget.Cast(ws.CreateWidget(WidgetType.CanvasWidgetTypeID, passive, new Color(1, 1, 1, 1), 1, m_wBigRoot));
			if (m_wBigCanvas)
			{
				FrameSlot.SetAnchorMin(m_wBigCanvas, 0, 0);
				FrameSlot.SetAnchorMax(m_wBigCanvas, 1, 1);
				FrameSlot.SetOffsets(m_wBigCanvas, 0, 0, 0, 0);
				m_wBigCanvas.SetDrawCommands(m_aCmds);
			}
			m_wBigRoot.SetVisible(false);
		}

		BuildScreenQuad();
		m_bBuilt = true;
	}

	//------------------------------------------------------------------------------------------------
	protected void BuildScreenQuad()
	{
		if (!m_Owner || !m_Owner.GetWorld())
			return;
		m_Screen = GenericEntity.Cast(GetGame().SpawnEntity(GenericEntity, m_Owner.GetWorld()));
		if (!m_Screen)
			return;

		int numVerts[] = {4};
		int numIndices[] = {12};
		string materials[] = {MATERIAL};
		m_MeshRes = MeshObject.Create(1, numVerts, numIndices, materials, MeshObjectFlags.UPDATE_BOUNDBOX);
		if (!m_MeshRes || !m_MeshRes.IsValid())
		{
			SCR_EntityHelper.DeleteEntityAndChildren(m_Screen);
			m_Screen = null;
			return;
		}

		vector verts[4];
		verts[0] = F35R_CockpitHotspots.PCD_TL;
		verts[1] = F35R_CockpitHotspots.PCD_TR;
		verts[2] = F35R_CockpitHotspots.PCD_BR;
		verts[3] = F35R_CockpitHotspots.PCD_BL;
		float uvs[8] = {0, 0, 1, 0, 1, 1, 0, 1};
		int indices[12] = {0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2};

		MeshObject mesh = m_MeshRes.GetResource().ToMeshObject();
		mesh.UpdateVerts(0, verts, uvs);
		mesh.UpdateIndices(0, indices);
		m_Screen.SetObject(mesh, "");
		m_Screen.SetVComponentFlags(VCFlags.NOSHADOW | VCFlags.DYNAMICBBOX);
		m_Owner.AddChild(m_Screen, -1, EAddChildFlags.AUTO_TRANSFORM);
		vector local[4];
		Math3D.MatrixIdentity4(local);
		m_Screen.SetLocalTransform(local);
		m_Screen.Update();

		if (m_wRT)
			m_wRT.SetRenderTarget(m_Screen);
	}

	//------------------------------------------------------------------------------------------------
	void Destroy()
	{
		bool jetGoing = !m_Owner || m_Owner.IsDeleted();
		if (m_wRT && m_Screen && !jetGoing && !m_Screen.IsDeleted())
			m_wRT.RemoveRenderTarget(m_Screen);
		if (m_Screen && !jetGoing)
			SCR_EntityHelper.DeleteEntityAndChildren(m_Screen);
		m_Screen = null;

		if (m_wRT)
			m_wRT.RemoveFromHierarchy();
		if (m_wBigRoot)
			m_wBigRoot.RemoveFromHierarchy();

		m_wRT = null;
		m_wRtLayout = null;
		m_wRtCanvas = null;
		m_wBigRoot = null;
		m_wBigCanvas = null;
		m_aCmds.Clear();
		m_aLines.Clear();
		m_aTexts.Clear();
		m_aHotspots.Clear();
		m_bBuilt = false;
	}

	//------------------------------------------------------------------------------------------------
	bool IsBigViewVisible()
	{
		return m_bBigVisible;
	}

	void CycleLayoutMode()
	{
		m_iLayoutMode = 1 - m_iLayoutMode;
	}

	string GetLayoutName()
	{
		if (m_iLayoutMode == 0)
			return "4P";
		return "2H";
	}

	void SetBrightnessMode(int mode)
	{
		if (!m_Sys)
			return;
		float target = 1.0;
		if (mode == 0)
			target = 0.30; // NVG
		else if (mode == 1)
			target = 0.62; // NGT
		float delta = target - m_Sys.GetPcdBrightness();
		m_Sys.AdjustPcdBrightness(delta);
	}

	string GetBrightnessName()
	{
		if (m_Sys && m_Sys.GetPcdBrightness() < 0.45)
			return "NVG";
		if (m_Sys && m_Sys.GetPcdBrightness() < 0.75)
			return "NGT";
		return "DAY";
	}

	void CycleBrightnessMode()
	{
		if (!m_Sys)
			return;
		float cur = m_Sys.GetPcdBrightness();
		if (cur > 0.75)
			m_Sys.AdjustPcdBrightness(-0.35);
		else if (cur > 0.45)
			m_Sys.AdjustPcdBrightness(-0.35);
		else
			m_Sys.AdjustPcdBrightness(0.75);
	}

	void RequestToggleBigViewDebounced()
	{
		if (m_fBigDebounce > 0.0)
			return;
		m_fBigDebounce = 0.30;
		m_bBigVisible = !m_bBigVisible;
		if (m_wBigRoot)
			m_wBigRoot.SetVisible(m_bBigVisible);
	}

	bool ScreenToBigViewUV(int mx, int my, out float outU, out float outV)
	{
		outU = 0.0;
		outV = 0.0;
		if (!m_bBigVisible || !m_wBigRoot)
			return false;
		float px;
		float py;
		float pw;
		float ph;
		m_wBigRoot.GetScreenPos(px, py);
		m_wBigRoot.GetScreenSize(pw, ph);
		if (pw < 10.0 || ph < 10.0)
			return false;
		if (mx < px || mx > px + pw || my < py || my > py + ph)
			return false;
		outU = (mx - px) / pw;
		outV = (my - py) / ph;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	void HandleClickUV(float u, float v)
	{
		float x = u * W;
		float y = v * H;
		for (int i = m_iHotspotUsed - 1; i >= 0; i--)
		{
			F35R_PcdHotspot hs = m_aHotspots[i];
			if (x >= hs.x0 && x <= hs.x1 && y >= hs.y0 && y <= hs.y1)
			{
				ExecuteCommand(hs.cmdId, hs.param);
				if (m_Sys)
					m_Sys.PlaySwitchClickSound();
				return;
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void ExecuteCommand(int cmdId, int param)
	{
		if (!m_Efm || !m_Sys)
			return;

		if (cmdId == CMD_SET_PAGE)
		{
			int portalIdx = param / 10;
			int pageId = param % 10;
			if (portalIdx >= 0 && portalIdx < 4 && pageId >= 0 && pageId < PAGE_COUNT)
				m_aPortalPage[portalIdx] = pageId;
		}
		else if (cmdId == CMD_TOGGLE_LAYOUT)
		{
			m_iLayoutMode = 1 - m_iLayoutMode;
		}
		else if (cmdId == CMD_TOGGLE_BIG)
		{
			m_bBigVisible = !m_bBigVisible;
			if (m_wBigRoot)
				m_wBigRoot.SetVisible(m_bBigVisible);
		}
		else if (cmdId == CMD_TOGGLE_STOVL)
		{
			m_Sys.ToggleStovlMode();
		}
		else if (cmdId == CMD_BINGO_DEC)
		{
			m_Sys.AdjustBingoKg(-200.0);
		}
		else if (cmdId == CMD_BINGO_INC)
		{
			m_Sys.AdjustBingoKg(200.0);
		}
		else if (cmdId == CMD_TOGGLE_DUMP)
		{
			m_Sys.ToggleSysFlag(F35R_SystemsManagerComponent.SYS_FUEL_DUMP);
		}
		else if (cmdId == CMD_TOGGLE_HYD_ISOL)
		{
			m_Sys.ToggleSysFlag(F35R_SystemsManagerComponent.SYS_HYD_B_ISOL);
		}
		else if (cmdId == CMD_CYCLE_SPDBRK)
		{
			float cur = m_Efm.GetManualSpeedbrake();
			if (cur < 0.25)
				m_Efm.SetManualSpeedbrake(0.5);
			else if (cur < 0.75)
				m_Efm.SetManualSpeedbrake(1.0);
			else
				m_Efm.SetManualSpeedbrake(0.0);
		}
		else if (cmdId == CMD_TRIM_RESET)
		{
			m_Efm.RequestTrimReset();
		}
		else if (cmdId == CMD_RNG_DEC)
		{
			m_iTsdRangeKm = Math.Max(5, m_iTsdRangeKm / 2);
		}
		else if (cmdId == CMD_RNG_INC)
		{
			m_iTsdRangeKm = Math.Min(80, m_iTsdRangeKm * 2);
		}
		else if (cmdId == CMD_TOGGLE_RADAR)
		{
			m_Sys.ToggleSysFlag(F35R_SystemsManagerComponent.SYS_RADAR_OPR);
		}
		else if (cmdId == CMD_TOGGLE_ARM)
		{
			m_Sys.ToggleMasterArm();
		}
		else if (cmdId == CMD_TOGGLE_BAYS)
		{
			m_Sys.ToggleWeaponBays();
		}
		else if (cmdId == CMD_STEP_STA)
		{
			m_iSelectedStation = (m_iSelectedStation + 1) % 11;
		}
		else if (cmdId == CMD_CYCLE_TANKS)
		{
			if (m_Tanks)
				m_Tanks.RequestCycleTankMode();
		}
		else if (cmdId == CMD_JETTISON)
		{
			if (m_Tanks)
				m_Tanks.RequestJettisonTanks();
		}
		else if (cmdId == CMD_ACK_CAUT)
		{
			m_Sys.AcknowledgeMasterCaution();
		}
		else if (cmdId == CMD_SET_CHK_MODE)
		{
			m_iChkMode = param % 3;
			for (int c = 0; c < 6; c++)
				m_aChkDone[c] = false;
		}
		else if (cmdId == CMD_TOGGLE_CHK_ITEM)
		{
			if (param >= 0 && param < 6)
				m_aChkDone[param] = !m_aChkDone[param];
		}
		else if (cmdId == CMD_RESET_CHK)
		{
			for (int r = 0; r < 6; r++)
				m_aChkDone[r] = false;
		}
	}

	//------------------------------------------------------------------------------------------------
	void Update(float dt)
	{
		if (!m_bBuilt || !m_Efm || !m_Sys || System.IsConsoleApp())
			return;

		if (m_fBigDebounce > 0.0)
			m_fBigDebounce = Math.Max(0.0, m_fBigDebounce - dt);

		m_fBlink += dt;
		m_fDrawTimer -= dt;
		if (m_fDrawTimer > 0.0)
			return;
		m_fDrawTimer = 0.066; // ~15 Hz PCD refresh

		bool powered = m_Bus && m_Bus.IsAvionicsPowered();
		if (m_wBigRoot && !powered && m_bBigVisible)
		{
			m_bBigVisible = false;
			m_wBigRoot.SetVisible(false);
		}

		F35EFM_TelemetryState tel = m_Efm.GetTelemetry();
		if (!tel)
			return;

		BeginDraw();
		if (!powered)
		{
			DrawText(W * 0.5 - 60.0, H * 0.5, "PCD OFF", C_DIM, 24.0);
			if (m_wFabBus)
				m_wFabBus.SetText("BUS OFF");
			EndDraw();
			return;
		}

		if (!m_Bus.IsBootComplete())
		{
			int pct = Math.Round(m_Bus.GetBootProgress01() * 100.0);
			DrawText(W * 0.5 - 110.0, H * 0.45, "F-35B AVIONICS BOOT", C_CYAN, 22.0);
			DrawText(W * 0.5 - 60.0, H * 0.52, "BIT " + pct.ToString() + "%%", C_GREEN, 18.0);
			EndDraw();
			return;
		}

		UpdateFabWidgets(tel);
		DrawFabButtons();

		// Draw active portals
		if (m_iLayoutMode == 0)
		{
			float pw = 394.0;
			for (int p = 0; p < 4; p++)
			{
				float x0 = 6.0 + p * 398.0;
				DrawPortal(p, x0, 44.0, pw, 574.0, m_aPortalPage[p], tel);
			}
		}
		else
		{
			DrawPortal(0, 6.0, 44.0, 790.0, 574.0, m_aPortalPage[0], tel);
			DrawPortal(1, 804.0, 44.0, 790.0, 574.0, m_aPortalPage[1], tel);
		}

		EndDraw();
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateFabWidgets(F35EFM_TelemetryState tel)
	{
		if (m_wFabBus)
			m_wFabBus.SetText(m_Bus.GetBusLabel());
		if (m_wFabArm)
		{
			if (m_Sys.IsMasterArmOn())
			{
				m_wFabArm.SetText("MASTER ARM");
				m_wFabArm.SetColorInt(C_RED);
			}
			else
			{
				m_wFabArm.SetText("SAFE");
				m_wFabArm.SetColorInt(C_GREEN);
			}
		}
		if (m_wFabAlert)
		{
			string alert = m_Sys.GetPrimaryAlertText();
			if (alert == "")
			{
				m_wFabAlert.SetText("NO CAUTION");
				m_wFabAlert.SetColorInt(C_GREEN);
			}
			else
			{
				m_wFabAlert.SetText(alert);
				if (m_Sys.HasMasterWarning())
					m_wFabAlert.SetColorInt(C_RED);
				else
					m_wFabAlert.SetColorInt(C_AMBER);
			}
		}
		if (m_wFabFuelGw)
		{
			int fuelLb = Math.Round(tel.m_fFuelKg * 2.20462);
			m_wFabFuelGw.SetText("FUEL " + fuelLb.ToString() + " LB");
		}
		if (m_wFabCni)
		{
			m_wFabCni.SetText("TCN " + m_Sys.GetTacanChannel().ToString() + "X  L" + m_Sys.GetLaserCode().ToString());
		}
		if (m_wFabMode)
		{
			if (m_iLayoutMode == 0)
				m_wFabMode.SetText("4P");
			else
				m_wFabMode.SetText("2H");
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawFabButtons()
	{
		// Interactive right-side FAB toggle buttons
		AddButton(1340.0, 4.0, 76.0, 30.0, "LYT", C_CYAN, CMD_TOGGLE_LAYOUT, 0);
		AddButton(1422.0, 4.0, 76.0, 30.0, "EXP", C_CYAN, CMD_TOGGLE_BIG, 0);
		AddButton(1504.0, 4.0, 88.0, 30.0, "ACK", C_AMBER, CMD_ACK_CAUT, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawPortal(int portalIdx, float x0, float y0, float w, float h, int pageId, F35EFM_TelemetryState tel)
	{
		DrawRect(x0, y0, x0 + w, y0 + h, C_FRAME, 2.0);

		// Top clickable page selector tab bar
		float tabW = (w - 8.0) / PAGE_COUNT;
		for (int t = 0; t < PAGE_COUNT; t++)
		{
			float tx = x0 + 4.0 + t * tabW;
			int col = C_DIM;
			if (t == pageId)
				col = C_CYAN;
			AddButton(tx, y0 + 4.0, tabW - 2.0, 26.0, PageLabel(t), col, CMD_SET_PAGE, portalIdx * 10 + t);
		}

		float bx = x0 + 12.0;
		float by = y0 + 46.0;

		if (pageId == PAGE_EFI)
			DrawPageEFI(bx, by, w - 24.0, h - 56.0, tel);
		else if (pageId == PAGE_ENG)
			DrawPageENG(bx, by, w - 24.0, h - 56.0, tel);
		else if (pageId == PAGE_FUEL)
			DrawPageFUEL(bx, by, w - 24.0, h - 56.0, tel);
		else if (pageId == PAGE_FCS)
			DrawPageFCS(bx, by, w - 24.0, h - 56.0, tel);
		else if (pageId == PAGE_TSD)
			DrawPageTSD(bx, by, w - 24.0, h - 56.0, tel);
		else if (pageId == PAGE_SMS)
			DrawPageSMS(bx, by, w - 24.0, h - 56.0, tel);
		else
			DrawPageCAS(bx, by, w - 24.0, h - 56.0, tel);
	}

	//------------------------------------------------------------------------------------------------
	protected string PageLabel(int pageId)
	{
		if (pageId == PAGE_EFI) return "EFI";
		if (pageId == PAGE_ENG) return "ENG";
		if (pageId == PAGE_FUEL) return "FUEL";
		if (pageId == PAGE_FCS) return "FCS";
		if (pageId == PAGE_TSD) return "TSD";
		if (pageId == PAGE_SMS) return "SMS";
		return "CAS";
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawPageEFI(float x, float y, float w, float h, F35EFM_TelemetryState tel)
	{
		DrawText(x, y, "ELECTRONIC FLIGHT INST", C_LABEL, 16.0);
		float cx = x + w * 0.5;
		float cy = y + 150.0;
		float r = 90.0;
		DrawRect(cx - r, cy - r, cx + r, cy + r, C_FRAME, 1.5);

		// Artificial horizon line
		float bRad = tel.m_fRollDeg * Math.DEG2RAD;
		float cb = Math.Cos(bRad);
		float sb = Math.Sin(bRad);
		float py = Math.Clamp(tel.m_fPitchDeg * 2.2, -72.0, 72.0);
		DrawLine(cx - 72.0 * cb - py * sb, cy - 72.0 * sb + py * cb, cx + 72.0 * cb - py * sb, cy + 72.0 * sb + py * cb, C_CYAN, 2.5);
		DrawLine(cx - 18.0, cy, cx + 18.0, cy, C_AMBER, 2.0);

		int casKt = Math.Round(tel.m_fCASMs * 1.943844);
		int tasKt = Math.Round(tel.m_fTASMs * 1.943844);
		int mslFt = Math.Round(tel.m_fAltitudeMSLM * 3.28084);
		int aglFt = Math.Round(tel.m_fAltitudeAGLM * 3.28084);
		int hdg = Math.Round(tel.m_fHeadingDeg);
		if (hdg < 0) hdg += 360;

		float ry = y + 265.0;
		DrawText(x, ry, "KCAS  " + casKt.ToString() + "   M " + tel.m_fMach.ToString(4, 2), C_GREEN, 16.0);
		DrawText(x, ry + 26.0, "KTAS  " + tasKt.ToString(), C_WHITE, 15.0);
		DrawText(x, ry + 52.0, "BARO  " + mslFt.ToString() + " FT", C_GREEN, 16.0);
		DrawText(x, ry + 78.0, "RALT  " + aglFt.ToString() + " FT", C_CYAN, 15.0);
		DrawText(x, ry + 104.0, "HDG   " + hdg.ToString() + " DEG", C_WHITE, 15.0);
		DrawText(x, ry + 130.0, "AOA   " + tel.m_fAlphaDeg.ToString(4, 1) + "  G " + tel.m_fNz.ToString(3, 1), C_AMBER, 15.0);
		DrawText(x, ry + 156.0, "PITCH " + tel.m_fPitchDeg.ToString(4, 1) + "  ROLL " + tel.m_fRollDeg.ToString(4, 1), C_WHITE, 14.0);
		DrawText(x, ry + 186.0, "ISA T " + Math.Round(tel.m_fAirTempK - 273.15).ToString() + "C  QBAR " + Math.Round(tel.m_fQbarPa).ToString() + " Pa", C_DIM, 13.0);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawPageENG(float x, float y, float w, float h, F35EFM_TelemetryState tel)
	{
		DrawText(x, y, "F135-PW-600 / STOVL", C_LABEL, 16.0);
		DrawText(x, y + 36.0, "N1 FAN   " + tel.m_fN1Pct.ToString(5, 1) + " %%", C_GREEN, 17.0);
		DrawBar(x, y + 58.0, w, 14.0, tel.m_fN1Pct * 0.01, C_GREEN);

		DrawText(x, y + 84.0, "N2 CORE  " + tel.m_fN2Pct.ToString(5, 1) + " %%", C_GREEN, 17.0);
		DrawBar(x, y + 106.0, w, 14.0, tel.m_fN2Pct * 0.01, C_GREEN);

		int egtCol = C_GREEN;
		if (tel.m_fEgtC > 950.0) egtCol = C_RED;
		else if (tel.m_fEgtC > 820.0) egtCol = C_AMBER;
		DrawText(x, y + 132.0, "EGT      " + Math.Round(tel.m_fEgtC).ToString() + " C", egtCol, 17.0);

		int thrKn = Math.Round(tel.m_fThrustN * 0.001);
		int fanKn = Math.Round(tel.m_fLiftFanThrustN * 0.001);
		int rpL = Math.Round(tel.m_fRollPostLeftN * 0.001);
		int rpR = Math.Round(tel.m_fRollPostRightN * 0.001);
		string abStr = "DRY";
		int abCol = C_WHITE;
		if (tel.m_bAfterburner) { abStr = "MAX AB"; abCol = C_AMBER; }

		DrawText(x, y + 166.0, "CORE THR " + thrKn.ToString() + " kN  " + abStr, abCol, 15.0);
		DrawText(x, y + 194.0, "FF       " + Math.Round(tel.m_fFuelFlowKgS * 60.0).ToString() + " kg/min", C_WHITE, 15.0);
		DrawText(x, y + 224.0, "3BSM NOZ " + Math.Round(tel.m_fNozzleDeg).ToString() + " DEG", C_CYAN, 16.0);
		DrawBar(x, y + 246.0, w, 12.0, tel.m_fNozzleDeg / 95.0, C_CYAN);

		DrawText(x, y + 272.0, "LIFT FAN " + fanKn.ToString() + " kN  DOOR " + Math.Round(tel.m_fLiftFanDoor01 * 100.0).ToString() + "%%", C_CYAN, 15.0);
		DrawText(x, y + 300.0, "ROLL PST L " + rpL.ToString() + "  R " + rpR.ToString() + " kN", C_WHITE, 14.0);
		if (tel.m_bCompressorSurge)
			DrawText(x, y + 328.0, "COMPRESSOR SURGE!", C_RED, 16.0);
		else
			DrawText(x, y + 328.0, "RAM DRAG " + Math.Round(tel.m_fRamDragN * 0.001).ToString() + " kN", C_DIM, 14.0);

		string stLbl = "CONVERT STOVL";
		int stCol = C_CYAN;
		if (m_Efm.IsStovlModeCmd()) { stLbl = "CONVERT CTOL"; stCol = C_AMBER; }
		AddButton(x, y + 380.0, w, 40.0, stLbl, stCol, CMD_TOGGLE_STOVL, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawPageFUEL(float x, float y, float w, float h, F35EFM_TelemetryState tel)
	{
		DrawText(x, y, "FUEL 5-TANK SCHEMATIC", C_LABEL, 16.0);
		string tNames[5];
		tNames[0] = "F1 FWD";
		tNames[1] = "F2 AFT";
		tNames[2] = "F3 CTR";
		tNames[3] = "L WING";
		tNames[4] = "R WING";

		float tFuel[5];
		tFuel[0] = tel.m_fTankFuel0Kg;
		tFuel[1] = tel.m_fTankFuel1Kg;
		tFuel[2] = tel.m_fTankFuel2Kg;
		tFuel[3] = tel.m_fTankFuel3Kg;
		tFuel[4] = tel.m_fTankFuel4Kg;

		for (int i = 0; i < 5; i++)
		{
			float cap = Math.Max(m_Efm.GetTankCapacityKg(i), 1.0);
			float pct = Math.Clamp(tFuel[i] / cap, 0.0, 1.0);
			float ry = y + 34.0 + i * 44.0;
			int barCol = C_GREEN;
			if (pct < 0.2) barCol = C_RED;
			else if (pct < 0.35) barCol = C_AMBER;
			DrawText(x, ry, tNames[i] + "  " + Math.Round(tFuel[i]).ToString() + " / " + Math.Round(cap).ToString() + " kg", C_WHITE, 14.0);
			DrawBar(x, ry + 20.0, w, 12.0, pct, barCol);
		}

		int totKg = Math.Round(tel.m_fFuelKg);
		int totLb = Math.Round(tel.m_fFuelKg * 2.20462);
		int bingoKg = Math.Round(m_Sys.GetBingoKg());
		float cgPct = 30.0 - tel.m_vCgLocal[2] * 12.0;

		DrawText(x, y + 266.0, "TOTAL  " + totKg.ToString() + " kg (" + totLb.ToString() + " lb)", C_GREEN, 16.0);
		DrawText(x, y + 294.0, "BINGO  " + bingoKg.ToString() + " kg", C_AMBER, 15.0);
		DrawText(x, y + 322.0, "CG     " + cgPct.ToString(4, 1) + " %% MAC", C_CYAN, 15.0);

		float bw = (w - 16.0) / 3.0;
		AddButton(x, y + 380.0, bw, 38.0, "BINGO -", C_WHITE, CMD_BINGO_DEC, 0);
		AddButton(x + bw + 8.0, y + 380.0, bw, 38.0, "BINGO +", C_WHITE, CMD_BINGO_INC, 0);
		string dLbl = "DUMP";
		int dCol = C_DIM;
		if (m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_FUEL_DUMP)) { dLbl = "DUMP ON"; dCol = C_AMBER; }
		AddButton(x + (bw + 8.0) * 2.0, y + 380.0, bw, 38.0, dLbl, dCol, CMD_TOGGLE_DUMP, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawPageFCS(float x, float y, float w, float h, F35EFM_TelemetryState tel)
	{
		DrawText(x, y, "FCS / DUAL HYDRAULICS", C_LABEL, 16.0);
		string claw = "CTOL NORM";
		if (tel.m_iClawMode == 1) claw = "PA APPROACH";
		else if (tel.m_iClawMode == 2) claw = "STOVL UCL";
		else if (tel.m_iClawMode == 3) claw = "DIRECT DEGRADED";

		DrawText(x, y + 34.0, "CLAW   " + claw, C_GREEN, 16.0);
		DrawText(x, y + 66.0, "TAIL   L " + tel.m_fTaileronLDeg.ToString(4, 1) + "   R " + tel.m_fTaileronRDeg.ToString(4, 1), C_WHITE, 15.0);
		DrawText(x, y + 94.0, "FLAP   L " + tel.m_fFlaperonLDeg.ToString(4, 1) + "   R " + tel.m_fFlaperonRDeg.ToString(4, 1), C_WHITE, 15.0);
		DrawText(x, y + 122.0, "LEF    " + tel.m_fLEFDeg.ToString(4, 1) + " DEG", C_WHITE, 15.0);
		DrawText(x, y + 150.0, "RUDD   L " + tel.m_fRudderLDeg.ToString(4, 1) + "   R " + tel.m_fRudderRDeg.ToString(4, 1), C_WHITE, 15.0);
		DrawText(x, y + 178.0, "SPDBRK " + Math.Round(tel.m_fSpeedbrake01 * 100.0).ToString() + "%%   NWS " + tel.m_fNoseSteerDeg.ToString(4, 1), C_CYAN, 15.0);

		int psiA = Math.Round(tel.m_fHydAPressure01 * 4000.0);
		int psiB = Math.Round(tel.m_fHydBPressure01 * 4000.0);
		if (m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_HYD_B_ISOL)) psiB = 0;

		DrawText(x, y + 224.0, "HYD A  " + psiA.ToString() + " PSI", C_GREEN, 16.0);
		DrawBar(x, y + 246.0, w, 14.0, psiA / 4000.0, C_GREEN);

		int bCol = C_GREEN;
		if (psiB < 2500) bCol = C_AMBER;
		if (psiB < 1000) bCol = C_RED;
		DrawText(x, y + 276.0, "HYD B  " + psiB.ToString() + " PSI", bCol, 16.0);
		DrawBar(x, y + 298.0, w, 14.0, psiB / 4000.0, bCol);

		float bw = (w - 16.0) / 3.0;
		AddButton(x, y + 380.0, bw, 38.0, "HYD B", bCol, CMD_TOGGLE_HYD_ISOL, 0);
		AddButton(x + bw + 8.0, y + 380.0, bw, 38.0, "SPDBRK", C_CYAN, CMD_CYCLE_SPDBRK, 0);
		AddButton(x + (bw + 8.0) * 2.0, y + 380.0, bw, 38.0, "TRIM RST", C_WHITE, CMD_TRIM_RESET, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawPageTSD(float x, float y, float w, float h, F35EFM_TelemetryState tel)
	{
		DrawText(x, y, "TACTICAL SITUATION " + m_iTsdRangeKm.ToString() + " KM", C_LABEL, 16.0);
		float cx = x + w * 0.5;
		float cy = y + 205.0;
		float r = 130.0;
		// Range square & crosshairs
		DrawRect(cx - r, cy - r, cx + r, cy + r, C_FRAME, 1.5);
		DrawLine(cx - r, cy, cx + r, cy, C_FRAME, 1.0);
		DrawLine(cx, cy - r, cx, cy + r, C_FRAME, 1.0);
		// Ownship icon
		DrawLine(cx, cy - 10.0, cx - 8.0, cy + 8.0, C_GREEN, 2.0);
		DrawLine(cx, cy - 10.0, cx + 8.0, cy + 8.0, C_GREEN, 2.0);
		DrawLine(cx - 8.0, cy + 8.0, cx + 8.0, cy + 8.0, C_GREEN, 2.0);

		string rdrStr = "RDR STBY";
		int rdrCol = C_DIM;
		if (m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_RADAR_OPR)) { rdrStr = "RDR OPR"; rdrCol = C_GREEN; }
		string rwrStr = "RWR CLR";
		F35R_SensorSuiteComponent sens = F35R_SensorSuiteComponent.Cast(m_Owner.FindComponent(F35R_SensorSuiteComponent));
		if (sens)
		{
			if (sens.GetMaxRwrLevel() >= 2)
				rwrStr = "RWR LOCK";
			else if (sens.GetMaxRwrLevel() == 1)
				rwrStr = "RWR TRK";
		}
		DrawText(x, y + 328.0, "TCN " + m_Sys.GetTacanChannel().ToString() + "X  " + rdrStr + "  " + rwrStr, rdrCol, 14.0);

		F35R_EotsLaserComponent eots = F35R_EotsLaserComponent.Cast(m_Owner.FindComponent(F35R_EotsLaserComponent));
		if (eots)
		{
			string laseTag = "EOTS " + eots.GetThermalPaletteName() + " " + eots.GetZoomLabel() + " " + eots.GetTrackModeName();
			if (eots.IsSelfLasing())
				laseTag = laseTag + " LSR";
			DrawText(x, y + 350.0, laseTag, C_LABEL, 13.0);
		}

		float bw = (w - 16.0) / 3.0;
		AddButton(x, y + 380.0, bw, 38.0, "RNG -", C_WHITE, CMD_RNG_DEC, 0);
		AddButton(x + bw + 8.0, y + 380.0, bw, 38.0, "RNG +", C_WHITE, CMD_RNG_INC, 0);
		AddButton(x + (bw + 8.0) * 2.0, y + 380.0, bw, 38.0, rdrStr, rdrCol, CMD_TOGGLE_RADAR, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawPageSMS(float x, float y, float w, float h, F35EFM_TelemetryState tel)
	{
		DrawText(x, y, "STORES MGMT (11 STA)", C_LABEL, 16.0);
		int count = m_Efm.GetStoreCount();
		for (int i = 0; i < count; i++)
		{
			F35EFM_StoreStation st = m_Efm.GetStoreStation(i);
			float ry = y + 30.0 + i * 26.0;
			string tag = "EMPTY";
			int col = C_DIM;
			if (st && st.m_bAttached)
			{
				if (st.m_bInBay) tag = "BAY " + Math.Round(st.m_fMassKg).ToString() + " kg";
				else tag = "EXT " + Math.Round(st.m_fMassKg).ToString() + " kg";
				col = C_GREEN;
			}
			if (i == m_iSelectedStation) col = C_CYAN;
			DrawText(x, ry, "STA " + (i + 1).ToString() + "  " + tag, col, 13.0);
		}

		float bw = (w - 12.0) / 2.0;
		string aLbl = "MASTER SAFE";
		int aCol = C_GREEN;
		if (m_Sys.IsMasterArmOn()) { aLbl = "MASTER ARM"; aCol = C_RED; }
		AddButton(x, y + 340.0, bw, 34.0, aLbl, aCol, CMD_TOGGLE_ARM, 0);
		string bLbl = "BAYS CLSD";
		if (m_Sys.IsWeaponBaysOpen()) bLbl = "BAYS OPEN";
		AddButton(x + bw + 12.0, y + 340.0, bw, 34.0, bLbl, C_CYAN, CMD_TOGGLE_BAYS, 0);

		AddButton(x, y + 382.0, bw, 34.0, "STEP STA", C_WHITE, CMD_STEP_STA, 0);
		AddButton(x + bw + 12.0, y + 382.0, bw, 34.0, "DROP TANK", C_AMBER, CMD_CYCLE_TANKS, 0);
		AddButton(x, y + 424.0, w, 34.0, "JETTISON EXT TANKS", C_RED, CMD_JETTISON, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawPageCAS(float x, float y, float w, float h, F35EFM_TelemetryState tel)
	{
		DrawText(x, y, "ICAWS / CHECKLISTS", C_LABEL, 16.0);
		string alert = m_Sys.GetPrimaryAlertText();
		if (alert == "")
			DrawText(x, y + 30.0, "ALL SYSTEMS NOMINAL", C_GREEN, 15.0);
		else
			DrawText(x, y + 30.0, alert, C_AMBER, 15.0);

		float bw = (w - 12.0) / 3.0;
		AddButton(x, y + 58.0, bw, 28.0, "COLD", C_CYAN, CMD_SET_CHK_MODE, 0);
		AddButton(x + bw + 6.0, y + 58.0, bw, 28.0, "T/O", C_CYAN, CMD_SET_CHK_MODE, 1);
		AddButton(x + (bw + 6.0) * 2.0, y + 58.0, bw, 28.0, "STOVL", C_CYAN, CMD_SET_CHK_MODE, 2);

		string items[6];
		bool ok[6];
		BuildChecklist(tel, items, ok);

		for (int i = 0; i < 6; i++)
		{
			float ry = y + 98.0 + i * 44.0;
			bool done = ok[i] || m_aChkDone[i];
			string status = "WAIT";
			int col = C_AMBER;
			if (done) { status = "OK"; col = C_GREEN; }
			AddButton(x, ry, w, 36.0, "[" + status + "] " + items[i], col, CMD_TOGGLE_CHK_ITEM, i);
		}

		AddButton(x, y + 382.0, bw, 36.0, "ACK", C_AMBER, CMD_ACK_CAUT, 0);
		AddButton(x + bw + 6.0, y + 382.0, w - bw - 6.0, 36.0, "RESET CHK", C_WHITE, CMD_RESET_CHK, 0);
	}

	//------------------------------------------------------------------------------------------------
	protected void BuildChecklist(F35EFM_TelemetryState tel, out string items[6], out bool ok[6])
	{
		if (m_iChkMode == 0)
		{
			items[0] = "BATT ON (28V)";
			ok[0] = m_Bus.IsBatteryOn();
			items[1] = "PARK BRAKE SET";
			ok[1] = m_Efm.IsParkingBrakeOn();
			items[2] = "IPP ON & SPOOLED";
			ok[2] = m_Sys.IsIppOn() && m_Sys.GetIppSpool01() >= 0.9;
			items[3] = "CANOPY CLOSED";
			ok[3] = !m_Sys.IsCanopyOpenCmd();
			items[4] = "ENG START / N2>60";
			ok[4] = tel.m_fN2Pct >= 60.0;
			items[5] = "MAIN GEN 270V";
			ok[5] = m_Bus.IsMainGenOnline();
		}
		else if (m_iChkMode == 1)
		{
			items[0] = "CANOPY LOCKED";
			ok[0] = m_Sys.GetCanopyPos01() < 0.05;
			items[1] = "EXT LIGHTS ON";
			ok[1] = m_Sys.IsExtLightsOn();
			items[2] = "HYD A/B >3000 PSI";
			ok[2] = tel.m_fHydAPressure01 > 0.75 && tel.m_fHydBPressure01 > 0.75;
			items[3] = "NO MASTER WARN";
			ok[3] = !m_Sys.HasMasterWarning();
			items[4] = "PARK BRAKE REL";
			ok[4] = !m_Efm.IsParkingBrakeOn();
			items[5] = "GEAR UP >180 KT";
			ok[5] = tel.m_fGearAnim01 < 0.05;
		}
		else
		{
			items[0] = "KCAS <250 KT";
			ok[0] = tel.m_fCASMs * 1.943844 < 250.0;
			items[1] = "STOVL MODE ON";
			ok[1] = m_Efm.IsStovlModeCmd();
			items[2] = "GEAR DOWN 3-GRN";
			ok[2] = tel.m_fGearAnim01 >= 0.98;
			items[3] = "LIFT FAN OPEN";
			ok[3] = tel.m_fLiftFanDoor01 > 0.8;
			items[4] = "3BSM >80 DEG";
			ok[4] = tel.m_fNozzleDeg > 80.0;
			items[5] = "MASS <17622 KG";
			ok[5] = tel.m_fMassKg < 17622.0;
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void BeginDraw()
	{
		m_iLineUsed = 0;
		m_iTextUsed = 0;
		m_iHotspotUsed = 0;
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

	protected void DrawRect(float x0, float y0, float x1, float y1, int col, float width = 1.5)
	{
		DrawLine(x0, y0, x1, y0, col, width);
		DrawLine(x1, y0, x1, y1, col, width);
		DrawLine(x1, y1, x0, y1, col, width);
		DrawLine(x0, y1, x0, y0, col, width);
	}

	protected void DrawBar(float x, float y, float w, float h, float frac, int col)
	{
		float f = Math.Clamp(frac, 0.0, 1.0);
		DrawRect(x, y, x + w, y + h, C_FRAME, 1.2);
		float fillW = (w - 4.0) * f;
		if (fillW > 2.0)
			DrawLine(x + 2.0, y + h * 0.5, x + 2.0 + fillW, y + h * 0.5, col, h - 4.0);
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

	protected void AddButton(float x, float y, float w, float h, string label, int col, int cmdId, int param)
	{
		DrawRect(x, y, x + w, y + h, col, 1.5);
		DrawText(x + 8.0, y + h * 0.25, label, col, 13.0);
		if (m_iHotspotUsed < HOTSPOT_POOL)
		{
			F35R_PcdHotspot hs = m_aHotspots[m_iHotspotUsed];
			hs.x0 = x;
			hs.y0 = y;
			hs.x1 = x + w;
			hs.y1 = y + h;
			hs.cmdId = cmdId;
			hs.param = param;
			m_iHotspotUsed++;
		}
	}

	protected void EndDraw()
	{
		for (int i = m_iLineUsed; i < LINE_POOL; i++)
			m_aLines[i].m_iColor = 0;
		for (int j = m_iTextUsed; j < TEXT_POOL; j++)
		{
			m_aTexts[j].m_iColor = 0;
			m_aTexts[j].m_sText = "";
		}
		if (m_wRtCanvas)
			m_wRtCanvas.SetDrawCommands(m_aCmds);
		if (m_wBigCanvas && m_bBigVisible)
			m_wBigCanvas.SetDrawCommands(m_aCmds);
	}
}
