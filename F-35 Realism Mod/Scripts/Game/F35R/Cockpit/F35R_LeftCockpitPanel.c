//------------------------------------------------------------------------------------------------
//! F-35B left-console 3D physical cockpit panels (local client only, zero dedicated-server entities).
//!
//! Resolves the legacy clipping defect where the landing gear lever was crammed inside the 2x4
//! utility switch box by separating them into two authentic F-35B assemblies:
//!   1. Left Utility / Start Button Box (P_BOX_O = "-0.375 2.612 6.605"):
//!      Top Row:    BATT (W)  | IPP (Y)     | ENG START (R+guard) | CANOPY (B)
//!      Bottom Row: PARK BRK (Y) | LIGHTS (W) | MASTER ARM (R+guard) | STOVL MODE (B)
//!   2. Separated Forward-Left Landing Gear Sub-Panel (P_GEAR_O = "-0.258 2.658 6.648"):
//!      Vertical wheel-shaped Landing Gear Handle (COC_F35_GearHandle.et) with red knob transit
//!      lamp and individual 3-Green NOSE / LEFT / RIGHT downlock LEDs driven directly by F35_EFM.
//!
//! Zero per-frame heap allocations: all entities, procedural LED boxes, and highlight frame are
//! constructed once in BuildPanels() and only updated via SetLocalTransform / Show() in Update().
//------------------------------------------------------------------------------------------------
class F35R_LeftCockpitPanel
{
	static const int LSW_BATT = 0;
	static const int LSW_IPP = 1;
	static const int LSW_ENG = 2;
	static const int LSW_CANOPY = 3;
	static const int LSW_PARKBRAKE = 4;
	static const int LSW_LIGHTS = 5;
	static const int LSW_MASTERARM = 6;
	static const int LSW_STOVL = 7;
	static const int LSW_COUNT = 8;

	// Separated assembly origins in jet model space (+X right, +Y up, +Z forward)
	static const vector P_BOX_O = "-0.375 2.612 6.605";
	static const vector P_GEAR_O = "-0.258 2.658 6.648";
	static const vector P_X = "1 0 0";
	static const vector P_Y = "0 0.985 0.172";
	static const vector P_Z = "0 -0.172 0.985";

	static const float LEVER_DEG = 28.0;
	static const float GEAR_DEG = 24.0;
	static const float GUARD_DEG = 110.0;
	static const float PIVOT_Z = -0.004;
	static const float GEAR_PIVOT_Y = -0.010;
	static const float GEAR_PIVOT_Z = -0.006;

	static const ResourceName PF_LEVER_W = "{D5DB5625ED7ECB36}Prefabs/Vehicles/COC_F35B/Parts/Cockpit/COC_F35_SwLeverW.et";
	static const ResourceName PF_LEVER_Y = "{4FFBFE1E43F7CDA6}Prefabs/Vehicles/COC_F35B/Parts/Cockpit/COC_F35_SwLeverY.et";
	static const ResourceName PF_LEVER_R = "{5A32DC19FA69E9F9}Prefabs/Vehicles/COC_F35B/Parts/Cockpit/COC_F35_SwLeverR.et";
	static const ResourceName PF_LEVER_B = "{4D47180D0F67BCA0}Prefabs/Vehicles/COC_F35B/Parts/Cockpit/COC_F35_SwLeverB.et";
	static const ResourceName PF_GUARD = "{71DB2DD3EC3DA8C7}Prefabs/Vehicles/COC_F35B/Parts/Cockpit/COC_F35_SwGuard.et";
	static const ResourceName PF_GEAR = "{6D7959975C33F591}Prefabs/Vehicles/COC_F35B/Parts/Cockpit/COC_F35_GearHandle.et";
	static const ResourceName PF_GEARLAMP = "{0BC2C944F583CB28}Prefabs/Vehicles/COC_F35B/Parts/Cockpit/COC_F35_GearLamp.et";

	static const ResourceName MAT_PANEL = "{6F4D294F788A3A8C}Assets/Vehicles/COC_F35B/Cockpit/COC_F35_LedOff.emat";
	static const ResourceName MAT_LED_GREEN = "{D9F1D1877DF2C508}Assets/Vehicles/COC_F35B/Cockpit/COC_F35_LedGreen.emat";
	static const ResourceName MAT_LED_AMBER = "{7C622B7659E597FF}Assets/Vehicles/COC_F35B/Cockpit/COC_F35_LedAmber.emat";
	static const ResourceName MAT_HILITE = "{75C058BE9020FF27}Assets/Vehicles/COC_F35B/Cockpit/COC_F35_SwHilite.emat";

	protected IEntity m_Owner;
	protected F35EFM_ControllerComponent m_Efm;
	protected F35R_SystemsManagerComponent m_Sys;
	protected F35R_ElectricalBusComponent m_Bus;

	protected ref array<IEntity> m_aParts = {};
	protected ref array<ref Resource> m_aRes = {};
	protected ref array<IEntity> m_aLever = {};
	protected ref array<IEntity> m_aLedGreen = {};
	protected ref array<IEntity> m_aLedAmber = {};
	protected float m_aAngleShown[8];
	protected int m_aLedShown[8];

	protected IEntity m_GuardEng;
	protected IEntity m_GuardArm;
	protected IEntity m_GearLever;
	protected IEntity m_GearKnobLamp;
	protected IEntity m_LedGearNose;
	protected IEntity m_LedGearLeft;
	protected IEntity m_LedGearRight;
	protected IEntity m_LedGearTransit;
	protected IEntity m_Hilite;

	protected float m_fGuardEngShown = -1.0;
	protected float m_fGuardArmShown = -1.0;
	protected float m_fGearAngleShown = -99.0;
	protected bool m_bGearLampShown;
	protected bool m_bNoseShown;
	protected bool m_bLeftShown;
	protected bool m_bRightShown;
	protected bool m_bTransitShown;
	protected float m_fBlink;
	protected int m_iHiliteShown = -2;
	protected bool m_bBuilt;

	// Pre-allocated scratch buffers (zero heap allocation in Update)
	protected vector m_FrameBuf[4];

	//------------------------------------------------------------------------------------------------
	void F35R_LeftCockpitPanel(IEntity owner, F35EFM_ControllerComponent efm, F35R_SystemsManagerComponent sys, F35R_ElectricalBusComponent bus)
	{
		m_Owner = owner;
		m_Efm = efm;
		m_Sys = sys;
		m_Bus = bus;

		for (int i = 0; i < LSW_COUNT; i++)
		{
			m_aAngleShown[i] = -99.0;
			m_aLedShown[i] = -1;
		}

		if (!m_Owner || !m_Owner.GetWorld() || System.IsConsoleApp())
			return;

		BuildPanels();
	}

	//------------------------------------------------------------------------------------------------
	static float SwitchX(int i)
	{
		int col = i;
		if (col >= 4)
			col = col - 4;
		return -0.045 + 0.030 * col;
	}

	//------------------------------------------------------------------------------------------------
	static float SwitchY(int i)
	{
		if (i < 4)
			return 0.022;
		return -0.026;
	}

	//------------------------------------------------------------------------------------------------
	protected void BuildPanels()
	{
		if (m_bBuilt || !m_Owner)
			return;
		m_bBuilt = true;

		// 1. Left 8-switch button box housing plate (clean dark matte composite, 13.6 x 9.6 x 1.0 cm)
		MakeFrame(P_BOX_O, 0.0, 0.0, 0.004, 0.0, m_FrameBuf);
		SpawnBox(m_FrameBuf, Vector(0.0, 0.0, 0.0), Vector(0.068, 0.048, 0.005), MAT_PANEL);

		// 8 bat levers + dual green/amber LED bezels
		for (int i = 0; i < LSW_COUNT; i++)
		{
			ResourceName pf = PF_LEVER_B;
			if (i == LSW_BATT || i == LSW_LIGHTS)
				pf = PF_LEVER_W;
			else if (i == LSW_IPP || i == LSW_PARKBRAKE)
				pf = PF_LEVER_Y;
			else if (i == LSW_ENG || i == LSW_MASTERARM)
				pf = PF_LEVER_R;

			float sx = SwitchX(i);
			float sy = SwitchY(i);
			MakeFrame(P_BOX_O, sx, sy, PIVOT_Z, -LEVER_DEG, m_FrameBuf);
			IEntity lev = SpawnPrefab(pf, m_FrameBuf, null);
			m_aLever.Insert(lev);

			MakeFrame(P_BOX_O, sx, sy - 0.0155, -0.0010, 0.0, m_FrameBuf);
			IEntity lg = SpawnBox(m_FrameBuf, vector.Zero, Vector(0.0040, 0.0022, 0.0009), MAT_LED_GREEN);
			SetEntVisible(lg, false);
			m_aLedGreen.Insert(lg);

			MakeFrame(P_BOX_O, sx, sy - 0.0155, -0.0012, 0.0, m_FrameBuf);
			IEntity la = SpawnBox(m_FrameBuf, vector.Zero, Vector(0.0040, 0.0022, 0.0009), MAT_LED_AMBER);
			SetEntVisible(la, false);
			m_aLedAmber.Insert(la);
		}

		// Red flip guards on ENG START and MASTER ARM
		MakeFrame(P_BOX_O, SwitchX(LSW_ENG), SwitchY(LSW_ENG) + 0.0135, -0.0005, 0.0, m_FrameBuf);
		m_GuardEng = SpawnPrefab(PF_GUARD, m_FrameBuf, null);

		MakeFrame(P_BOX_O, SwitchX(LSW_MASTERARM), SwitchY(LSW_MASTERARM) + 0.0135, -0.0005, 0.0, m_FrameBuf);
		m_GuardArm = SpawnPrefab(PF_GUARD, m_FrameBuf, null);

		// 2. Separated Forward-Left Landing Gear Sub-Panel (clear > 4.9 cm right of button box)
		MakeFrame(P_GEAR_O, 0.0, 0.0, 0.004, 0.0, m_FrameBuf);
		SpawnBox(m_FrameBuf, vector.Zero, Vector(0.022, 0.041, 0.004), MAT_PANEL);

		// Dedicated wheel-shaped landing gear handle + red knob transit lamp
		MakeFrame(P_GEAR_O, 0.0, GEAR_PIVOT_Y, GEAR_PIVOT_Z, -GEAR_DEG, m_FrameBuf);
		m_GearLever = SpawnPrefab(PF_GEAR, m_FrameBuf, null);
		if (m_GearLever)
		{
			Math3D.MatrixIdentity4(m_FrameBuf);
			m_GearKnobLamp = SpawnPrefab(PF_GEARLAMP, m_FrameBuf, m_GearLever);
			SetEntVisible(m_GearKnobLamp, false);
		}

		// 3-Green downlock LEDs (NOSE top-center, LEFT bottom-left, RIGHT bottom-right) + Amber transit
		MakeFrame(P_GEAR_O, 0.0, 0.029, -0.0012, 0.0, m_FrameBuf);
		m_LedGearNose = SpawnBox(m_FrameBuf, vector.Zero, Vector(0.0036, 0.0030, 0.0010), MAT_LED_GREEN);
		SetEntVisible(m_LedGearNose, false);

		MakeFrame(P_GEAR_O, -0.009, 0.018, -0.0012, 0.0, m_FrameBuf);
		m_LedGearLeft = SpawnBox(m_FrameBuf, vector.Zero, Vector(0.0036, 0.0030, 0.0010), MAT_LED_GREEN);
		SetEntVisible(m_LedGearLeft, false);

		MakeFrame(P_GEAR_O, 0.009, 0.018, -0.0012, 0.0, m_FrameBuf);
		m_LedGearRight = SpawnBox(m_FrameBuf, vector.Zero, Vector(0.0036, 0.0030, 0.0010), MAT_LED_GREEN);
		SetEntVisible(m_LedGearRight, false);

		MakeFrame(P_GEAR_O, 0.0, 0.018, -0.0014, 0.0, m_FrameBuf);
		m_LedGearTransit = SpawnBox(m_FrameBuf, vector.Zero, Vector(0.0032, 0.0024, 0.0010), MAT_LED_AMBER);
		SetEntVisible(m_LedGearTransit, false);

		// 3. Cyan hover highlight frame (moves onto whichever hotspot the Alt+C cursor hovers over)
		MakeFrame(P_BOX_O, 0.0, 0.0, -0.0015, 0.0, m_FrameBuf);
		m_Hilite = SpawnHighlightFrame(m_FrameBuf);
		SetEntVisible(m_Hilite, false);
	}

	//------------------------------------------------------------------------------------------------
	void Update(float dt, int hoveredHotspotId)
	{
		if (!m_bBuilt || !m_Owner || !m_Efm || !m_Sys || System.IsConsoleApp())
			return;

		F35EFM_TelemetryState tel = m_Efm.GetTelemetry();
		if (!tel)
			return;

		m_fBlink += dt;
		bool blinkOn = Math.Mod(m_fBlink, 0.5) < 0.25;
		bool bus28 = m_Bus && m_Bus.IsAvionicsPowered();

		float engRate = Math.Min(1.0, dt * 10.0);

		// 8 left switches
		for (int i = 0; i < LSW_COUNT; i++)
		{
			bool isUp = IsSwitchUp(i);
			float tgtDeg = -LEVER_DEG;
			if (isUp)
				tgtDeg = LEVER_DEG;

			float curDeg = m_aAngleShown[i];
			if (curDeg < -90.0)
				curDeg = tgtDeg;
			else
				curDeg = curDeg + (tgtDeg - curDeg) * engRate;

			if (Math.AbsFloat(curDeg - m_aAngleShown[i]) > 0.05)
			{
				m_aAngleShown[i] = curDeg;
				IEntity lev = m_aLever[i];
				if (lev)
				{
					MakeFrame(P_BOX_O, SwitchX(i), SwitchY(i), PIVOT_Z, curDeg, m_FrameBuf);
					lev.SetLocalTransform(m_FrameBuf);
					lev.Update();
				}
			}

			int ledMode = 0;
			if (bus28 || i == LSW_BATT)
				ledMode = ComputeLedMode(i, isUp, tel, blinkOn);

			if (ledMode != m_aLedShown[i])
			{
				m_aLedShown[i] = ledMode;
				SetEntVisible(m_aLedGreen[i], ledMode == 1);
				SetEntVisible(m_aLedAmber[i], ledMode == 2);
			}
		}

		// Flip guards
		float tgtEngG = 0.0;
		if (m_Sys.IsEngGuardOpen())
			tgtEngG = GUARD_DEG;
		if (Math.AbsFloat(tgtEngG - m_fGuardEngShown) > 0.2)
		{
			m_fGuardEngShown = tgtEngG;
			if (m_GuardEng)
			{
				MakeFrame(P_BOX_O, SwitchX(LSW_ENG), SwitchY(LSW_ENG) + 0.0135, -0.0005, -tgtEngG, m_FrameBuf);
				m_GuardEng.SetLocalTransform(m_FrameBuf);
				m_GuardEng.Update();
			}
		}

		float tgtArmG = 0.0;
		if (m_Sys.IsArmGuardOpen())
			tgtArmG = GUARD_DEG;
		if (Math.AbsFloat(tgtArmG - m_fGuardArmShown) > 0.2)
		{
			m_fGuardArmShown = tgtArmG;
			if (m_GuardArm)
			{
				MakeFrame(P_BOX_O, SwitchX(LSW_MASTERARM), SwitchY(LSW_MASTERARM) + 0.0135, -0.0005, -tgtArmG, m_FrameBuf);
				m_GuardArm.SetLocalTransform(m_FrameBuf);
				m_GuardArm.Update();
			}
		}

		// Separated landing gear lever + 3-green downlock + red transit knob lamp
		float gTgt = -GEAR_DEG;
		if (!m_Efm.IsGearDownCmd())
			gTgt = GEAR_DEG;

		if (m_fGearAngleShown < -90.0)
			m_fGearAngleShown = gTgt;
		else
			m_fGearAngleShown = m_fGearAngleShown + (gTgt - m_fGearAngleShown) * Math.Min(1.0, dt * 8.0);

		if (m_GearLever)
		{
			MakeFrame(P_GEAR_O, 0.0, GEAR_PIVOT_Y, GEAR_PIVOT_Z, m_fGearAngleShown, m_FrameBuf);
			m_GearLever.SetLocalTransform(m_FrameBuf);
			m_GearLever.Update();
		}

		float gAnim = tel.m_fGearAnim01;
		bool gearTransit = bus28 && gAnim > 0.02 && gAnim < 0.98;
		bool gearDownLocked = bus28 && gAnim >= 0.98;

		if (gearTransit != m_bGearLampShown)
		{
			m_bGearLampShown = gearTransit;
			SetEntVisible(m_GearKnobLamp, gearTransit);
		}
		if (gearDownLocked != m_bNoseShown)
		{
			m_bNoseShown = gearDownLocked;
			SetEntVisible(m_LedGearNose, gearDownLocked);
		}
		if (gearDownLocked != m_bLeftShown)
		{
			m_bLeftShown = gearDownLocked;
			SetEntVisible(m_LedGearLeft, gearDownLocked);
		}
		if (gearDownLocked != m_bRightShown)
		{
			m_bRightShown = gearDownLocked;
			SetEntVisible(m_LedGearRight, gearDownLocked);
		}
		bool trOn = gearTransit && blinkOn;
		if (trOn != m_bTransitShown)
		{
			m_bTransitShown = trOn;
			SetEntVisible(m_LedGearTransit, trOn);
		}

		// Cyan 3D hover highlight frame (follows hovered hotspot across left box & gear sub-panel)
		if (hoveredHotspotId != m_iHiliteShown)
		{
			m_iHiliteShown = hoveredHotspotId;
			bool showLeft = hoveredHotspotId >= 0 && hoveredHotspotId <= F35R_CockpitHotspots.ID_SW_GEAR;
			SetEntVisible(m_Hilite, showLeft);
			if (showLeft && m_Hilite)
			{
				vector hp = F35R_CockpitHotspots.PosOf(hoveredHotspotId);
				m_FrameBuf[0] = P_X;
				m_FrameBuf[1] = P_Y;
				m_FrameBuf[2] = P_Z;
				m_FrameBuf[3] = hp - P_Z * 0.002;
				m_Hilite.SetLocalTransform(m_FrameBuf);
				m_Hilite.Update();
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsSwitchUp(int i)
	{
		if (i == LSW_BATT)
			return m_Bus && m_Bus.IsBatteryOn();
		if (i == LSW_IPP)
			return m_Sys && m_Sys.IsIppOn();
		if (i == LSW_ENG)
			return m_Efm && m_Efm.IsEngineStartCmd();
		if (i == LSW_CANOPY)
			return m_Sys && !m_Sys.IsCanopyOpenCmd();
		if (i == LSW_PARKBRAKE)
			return m_Efm && m_Efm.IsParkingBrakeOn();
		if (i == LSW_LIGHTS)
			return m_Sys && m_Sys.IsExtLightsOn();
		if (i == LSW_MASTERARM)
			return m_Sys && m_Sys.IsMasterArmOn();
		if (i == LSW_STOVL)
			return m_Efm && m_Efm.IsStovlModeCmd();
		return false;
	}

	//------------------------------------------------------------------------------------------------
	protected int ComputeLedMode(int i, bool isUp, F35EFM_TelemetryState tel, bool blinkOn)
	{
		if (i == LSW_BATT)
		{
			if (isUp)
				return 1;
			return 0;
		}
		if (i == LSW_IPP)
		{
			if (!isUp)
				return 0;
			if (m_Sys.GetIppSpool01() < 0.95)
			{
				if (blinkOn)
					return 2;
				return 0;
			}
			return 1;
		}
		if (i == LSW_ENG)
		{
			if (!isUp)
				return 0;
			if (tel.m_fN2Pct < 58.0)
			{
				if (blinkOn)
					return 2;
				return 0;
			}
			return 1;
		}
		if (i == LSW_CANOPY)
		{
			float cp = m_Sys.GetCanopyPos01();
			if (cp > 0.02 && cp < 0.98)
			{
				if (blinkOn)
					return 2;
				return 0;
			}
			if (isUp)
				return 1;
			return 2;
		}
		if (i == LSW_PARKBRAKE)
		{
			if (isUp)
				return 2;
			return 0;
		}
		if (i == LSW_LIGHTS)
		{
			if (isUp)
				return 1;
			return 0;
		}
		if (i == LSW_MASTERARM)
		{
			if (isUp)
				return 2;
			return 0;
		}
		if (i == LSW_STOVL)
		{
			if (!isUp)
				return 0;
			if (tel.m_fNozzleDeg < 75.0)
			{
				if (blinkOn)
					return 2;
				return 0;
			}
			return 1;
		}
		return 0;
	}

	//------------------------------------------------------------------------------------------------
	protected static void MakeFrame(vector origin, float x, float y, float z, float deg, out vector m[4])
	{
		float a = deg * Math.DEG2RAD;
		float ca = Math.Cos(a);
		float sa = Math.Sin(a);
		m[0] = P_X;
		m[1] = P_Y * ca + P_Z * sa;
		m[2] = P_Z * ca - P_Y * sa;
		m[3] = origin + P_X * x + P_Y * y + P_Z * z;
	}

	//------------------------------------------------------------------------------------------------
	protected IEntity SpawnPrefab(ResourceName resPath, vector frame[4], IEntity parent)
	{
		Resource rs = Resource.Load(resPath);
		if (!rs || !rs.IsValid())
			return null;

		EntitySpawnParams params = new EntitySpawnParams();
		params.TransformMode = ETransformMode.WORLD;
		vector wm[4];
		m_Owner.GetTransform(wm);
		params.Transform = wm;
		IEntity e = GetGame().SpawnEntityPrefabLocal(rs, m_Owner.GetWorld(), params);
		if (!e)
			return null;

		if (parent)
			parent.AddChild(e, -1, EAddChildFlags.AUTO_TRANSFORM);
		else
		{
			m_Owner.AddChild(e, -1, EAddChildFlags.AUTO_TRANSFORM);
			m_aParts.Insert(e);
		}
		e.SetLocalTransform(frame);
		e.Update();
		return e;
	}

	//------------------------------------------------------------------------------------------------
	protected IEntity SpawnBox(vector frame[4], vector c, vector h, ResourceName mat)
	{
		int numVerts[] = {24};
		int numIdx[] = {36};
		string mats[] = {mat};
		Resource res = MeshObject.Create(1, numVerts, numIdx, mats, MeshObjectFlags.UPDATE_BOUNDBOX);
		if (!res || !res.IsValid())
			return null;

		vector v0 = c + Vector(-h[0], -h[1], -h[2]);
		vector v1 = c + Vector(h[0], -h[1], -h[2]);
		vector v2 = c + Vector(h[0], -h[1], h[2]);
		vector v3 = c + Vector(-h[0], -h[1], h[2]);
		vector v4 = c + Vector(-h[0], h[1], -h[2]);
		vector v5 = c + Vector(h[0], h[1], -h[2]);
		vector v6 = c + Vector(h[0], h[1], h[2]);
		vector v7 = c + Vector(-h[0], h[1], h[2]);
		vector verts[] = {v2, v3, v0, v1, v7, v6, v5, v4, v4, v5, v1, v0, v6, v7, v3, v2, v7, v4, v0, v3, v5, v6, v2, v1};
		float uvs[] = {0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1};
		int indices[] = {0, 1, 2, 2, 3, 0, 4, 5, 6, 6, 7, 4, 8, 9, 10, 10, 11, 8, 12, 13, 14, 14, 15, 12, 16, 17, 18, 18, 19, 16, 20, 21, 22, 22, 23, 20};

		MeshObject mesh = res.GetResource().ToMeshObject();
		if (!mesh)
			return null;
		mesh.UpdateVerts(0, verts, uvs);
		mesh.UpdateIndices(0, indices);

		GenericEntity e = GenericEntity.Cast(GetGame().SpawnEntity(GenericEntity, m_Owner.GetWorld()));
		if (!e)
			return null;

		m_aRes.Insert(res);
		m_aParts.Insert(e);
		e.SetObject(mesh, "");
		e.SetVComponentFlags(VCFlags.NOSHADOW | VCFlags.DYNAMICBBOX);
		m_Owner.AddChild(e, -1, EAddChildFlags.AUTO_TRANSFORM);
		e.SetLocalTransform(frame);
		e.Update();
		return e;
	}

	//------------------------------------------------------------------------------------------------
	protected IEntity SpawnHighlightFrame(vector frame[4])
	{
		GenericEntity pivot = GenericEntity.Cast(GetGame().SpawnEntity(GenericEntity, m_Owner.GetWorld()));
		if (!pivot)
			return null;
		m_Owner.AddChild(pivot, -1, EAddChildFlags.AUTO_TRANSFORM);
		pivot.SetLocalTransform(frame);
		m_aParts.Insert(pivot);

		vector ident[4];
		Math3D.MatrixIdentity4(ident);
		vector centers[4];
		vector halves[4];
		centers[0] = Vector(0.0, 0.014, 0.0);
		halves[0] = Vector(0.014, 0.0006, 0.0006);
		centers[1] = Vector(0.0, -0.014, 0.0);
		halves[1] = Vector(0.014, 0.0006, 0.0006);
		centers[2] = Vector(-0.014, 0.0, 0.0);
		halves[2] = Vector(0.0006, 0.014, 0.0006);
		centers[3] = Vector(0.014, 0.0, 0.0);
		halves[3] = Vector(0.0006, 0.014, 0.0006);

		int numVerts[] = {24};
		int numIdx[] = {36};
		string mats[] = {MAT_HILITE};
		float uvs[] = {0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1};
		int indices[] = {0, 1, 2, 2, 3, 0, 4, 5, 6, 6, 7, 4, 8, 9, 10, 10, 11, 8, 12, 13, 14, 14, 15, 12, 16, 17, 18, 18, 19, 16, 20, 21, 22, 22, 23, 20};

		for (int b = 0; b < 4; b++)
		{
			Resource res = MeshObject.Create(1, numVerts, numIdx, mats, MeshObjectFlags.UPDATE_BOUNDBOX);
			if (!res || !res.IsValid())
				continue;
			vector c = centers[b];
			vector h = halves[b];
			vector v0 = c + Vector(-h[0], -h[1], -h[2]);
			vector v1 = c + Vector(h[0], -h[1], -h[2]);
			vector v2 = c + Vector(h[0], -h[1], h[2]);
			vector v3 = c + Vector(-h[0], -h[1], h[2]);
			vector v4 = c + Vector(-h[0], h[1], -h[2]);
			vector v5 = c + Vector(h[0], h[1], -h[2]);
			vector v6 = c + Vector(h[0], h[1], h[2]);
			vector v7 = c + Vector(-h[0], h[1], h[2]);
			vector verts[] = {v2, v3, v0, v1, v7, v6, v5, v4, v4, v5, v1, v0, v6, v7, v3, v2, v7, v4, v0, v3, v5, v6, v2, v1};
			MeshObject mesh = res.GetResource().ToMeshObject();
			if (!mesh)
				continue;
			mesh.UpdateVerts(0, verts, uvs);
			mesh.UpdateIndices(0, indices);
			GenericEntity ch = GenericEntity.Cast(GetGame().SpawnEntity(GenericEntity, m_Owner.GetWorld()));
			if (!ch)
				continue;
			m_aRes.Insert(res);
			ch.SetObject(mesh, "");
			ch.SetVComponentFlags(VCFlags.NOSHADOW | VCFlags.DYNAMICBBOX);
			pivot.AddChild(ch, -1, EAddChildFlags.AUTO_TRANSFORM);
			ch.SetLocalTransform(ident);
			ch.Update();
		}
		pivot.Update();
		return pivot;
	}

	//------------------------------------------------------------------------------------------------
	protected void SetEntVisible(IEntity e, bool on)
	{
		if (!e || e.IsDeleted())
			return;
		if (on)
			e.SetFlags(EntityFlags.VISIBLE, true);
		else
			e.ClearFlags(EntityFlags.VISIBLE, true);
	}

	//------------------------------------------------------------------------------------------------
	void Destroy()
	{
		bool jetGoing = !m_Owner || m_Owner.IsDeleted();
		if (!jetGoing)
		{
			for (int i = 0; i < m_aParts.Count(); i++)
			{
				IEntity e = m_aParts[i];
				if (e && !e.IsDeleted())
					SCR_EntityHelper.DeleteEntityAndChildren(e);
			}
		}
		m_aParts.Clear();
		m_aLever.Clear();
		m_aLedGreen.Clear();
		m_aLedAmber.Clear();
		m_aRes.Clear();
		m_GuardEng = null;
		m_GuardArm = null;
		m_GearLever = null;
		m_GearKnobLamp = null;
		m_LedGearNose = null;
		m_LedGearLeft = null;
		m_LedGearRight = null;
		m_LedGearTransit = null;
		m_Hilite = null;
		m_bBuilt = false;
	}
}
