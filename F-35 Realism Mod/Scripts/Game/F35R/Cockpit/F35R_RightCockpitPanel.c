//------------------------------------------------------------------------------------------------
//! Right-console 3D modeled clickable switch panel for the DCS F-35B cockpit.
//! Mirrors Driftusy's left-console panel (`COC_F35_Cockpit`) onto the right forward console
//! using Driftusy's verified 3D lever/guard/panel prefabs and LED materials.
//!
//! Local-only client visual (never instantiated on dedicated servers, never replicated).
//------------------------------------------------------------------------------------------------
class F35R_RightCockpitPanel
{
	static const int RSW_GEN = 0;
	static const int RSW_HYD_ISOL = 1;
	static const int RSW_ECS_OBOGS = 2;
	static const int RSW_FUEL_DUMP = 3;
	static const int RSW_RADAR = 4;
	static const int RSW_EOTS = 5;
	static const int RSW_RWR = 6;
	static const int RSW_CAUT_ACK = 7;
	static const int RSW_COUNT = 8;

	// Right forward panel frame in jet model space (mirrored across X=0 from COC_F35_Cockpit)
	static const vector RP_O = "0.365 2.622 6.617";
	static const vector RP_X = "1 0 0";
	static const vector RP_Y = "0 0.985 0.172";
	static const vector RP_Z = "0 -0.172 0.985";

	static const float LEVER_DEG = 28.0;
	static const float GUARD_DEG = 110.0;
	static const float PIVOT_Z = -0.003;

	static const ResourceName PF_PANEL = "{9C9AFA08DC56E3EE}Prefabs/Vehicles/COC_F35B/Parts/Cockpit/COC_F35_SwPanel.et";
	static const ResourceName PF_LEVER_W = "{D5DB5625ED7ECB36}Prefabs/Vehicles/COC_F35B/Parts/Cockpit/COC_F35_SwLeverW.et";
	static const ResourceName PF_LEVER_Y = "{4FFBFE1E43F7CDA6}Prefabs/Vehicles/COC_F35B/Parts/Cockpit/COC_F35_SwLeverY.et";
	static const ResourceName PF_LEVER_R = "{5A32DC19FA69E9F9}Prefabs/Vehicles/COC_F35B/Parts/Cockpit/COC_F35_SwLeverR.et";
	static const ResourceName PF_LEVER_B = "{4D47180D0F67BCA0}Prefabs/Vehicles/COC_F35B/Parts/Cockpit/COC_F35_SwLeverB.et";
	static const ResourceName PF_GUARD = "{71DB2DD3EC3DA8C7}Prefabs/Vehicles/COC_F35B/Parts/Cockpit/COC_F35_SwGuard.et";

	static const ResourceName MAT_LED_GREEN = "{D9F1D1877DF2C508}Assets/Vehicles/COC_F35B/Cockpit/COC_F35_LedGreen.emat";
	static const ResourceName MAT_LED_AMBER = "{7C622B7659E597FF}Assets/Vehicles/COC_F35B/Cockpit/COC_F35_LedAmber.emat";
	static const ResourceName MAT_HILITE = "{75C058BE9020FF27}Assets/Vehicles/COC_F35B/Cockpit/COC_F35_SwHilite.emat";

	protected COC_F35_FlightComponent m_Flight;
	protected F35R_SystemsManagerComponent m_Sys;
	protected IEntity m_Owner;

	protected ref array<IEntity> m_aParts = {};
	protected ref array<ref Resource> m_aRes = {};
	protected ref array<IEntity> m_aLever = {};
	protected ref array<IEntity> m_aLedGreen = {};
	protected ref array<IEntity> m_aLedAmber = {};
	protected ref array<float> m_aAngleShown = {};
	protected ref array<int> m_aLedState = {};

	protected IEntity m_GuardDump;
	protected IEntity m_Hilite;
	protected float m_fGuardDumpShown = -1.0;
	protected float m_fBlink;
	protected int m_iLookedSwitch = -1;
	protected int m_iHiliteShown = -2;
	protected bool m_bDumpGuardOpen;
	protected int m_iBacklightMode = 1;

	//------------------------------------------------------------------------------------------------
	void F35R_RightCockpitPanel(COC_F35_FlightComponent flight, F35R_SystemsManagerComponent sys)
	{
		m_Flight = flight;
		m_Sys = sys;
		if (!m_Flight || !m_Sys || System.IsConsoleApp())
			return;

		m_Owner = m_Flight.GetOwner();
		if (!m_Owner)
			return;

		BuildPanel();
	}

	//------------------------------------------------------------------------------------------------
	static float SwitchX(int i)
	{
		int col = i;
		if (col >= 4)
			col = col - 4;
		return -0.045 + 0.03 * col;
	}

	//------------------------------------------------------------------------------------------------
	static float SwitchY(int i)
	{
		if (i < 4)
			return 0.010;
		return -0.052;
	}

	//------------------------------------------------------------------------------------------------
	protected static void Frame(float x, float y, float z, float deg, out vector m[4])
	{
		float a = deg * Math.DEG2RAD;
		float ca = Math.Cos(a);
		float sa = Math.Sin(a);
		m[0] = RP_X;
		m[1] = RP_Y * ca + RP_Z * sa;
		m[2] = RP_Z * ca - RP_Y * sa;
		m[3] = RP_O + RP_X * x + RP_Y * y + RP_Z * z;
	}

	//------------------------------------------------------------------------------------------------
	protected void BuildPanel()
	{
		vector m[4];
		Frame(0, 0, 0, 0, m);
		SpawnModel(PF_PANEL, m);

		for (int i = 0; i < RSW_COUNT; i++)
		{
			ResourceName leverPF = PF_LEVER_W;
			if (i == RSW_HYD_ISOL || i == RSW_RWR)
				leverPF = PF_LEVER_Y;
			else if (i == RSW_ECS_OBOGS || i == RSW_RADAR)
				leverPF = PF_LEVER_B;
			else if (i == RSW_FUEL_DUMP || i == RSW_CAUT_ACK)
				leverPF = PF_LEVER_R;

			Frame(SwitchX(i), SwitchY(i), PIVOT_Z, -LEVER_DEG, m);
			m_aLever.Insert(SpawnModel(leverPF, m));
			m_aAngleShown.Insert(-999.0);

			float lx = SwitchX(i);
			float ly = SwitchY(i) - 0.0165;
			IEntity g = SpawnBox(Vector(lx, ly, -0.0010), Vector(0.0040, 0.0024, 0.0010), MAT_LED_GREEN);
			IEntity a = SpawnBox(Vector(lx, ly, -0.0011), Vector(0.0040, 0.0024, 0.0010), MAT_LED_AMBER);
			ShowEntity(g, false);
			ShowEntity(a, false);
			m_aLedGreen.Insert(g);
			m_aLedAmber.Insert(a);
			m_aLedState.Insert(0);
		}

		// Red flip guard over FUEL DUMP
		Frame(SwitchX(RSW_FUEL_DUMP), SwitchY(RSW_FUEL_DUMP) + 0.0135, 0, 0, m);
		m_GuardDump = SpawnModel(PF_GUARD, m);

		// Cyan look-at highlight frame (4 thin border bars)
		Frame(0, 0, 0, 0, m);
		GenericEntity pivot = GenericEntity.Cast(GetGame().SpawnEntity(GenericEntity, m_Owner.GetWorld()));
		if (pivot)
		{
			m_Owner.AddChild(pivot, -1, EAddChildFlags.AUTO_TRANSFORM);
			pivot.SetLocalTransform(m);
			pivot.Update();
			m_aParts.Insert(pivot);
			m_Hilite = pivot;

			SpawnBoxChild(pivot, Vector(0, 0.0128, -0.0005), Vector(0.0128, 0.0005, 0.0005), MAT_HILITE);
			SpawnBoxChild(pivot, Vector(0, -0.0128, -0.0005), Vector(0.0128, 0.0005, 0.0005), MAT_HILITE);
			SpawnBoxChild(pivot, Vector(-0.0128, 0, -0.0005), Vector(0.0005, 0.0128, 0.0005), MAT_HILITE);
			SpawnBoxChild(pivot, Vector(0.0128, 0, -0.0005), Vector(0.0005, 0.0128, 0.0005), MAT_HILITE);
			ShowEntity(m_Hilite, false);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected IEntity SpawnModel(ResourceName res, vector frame[4])
	{
		if (!m_Owner)
			return null;

		Resource rs = Resource.Load(res);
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

		m_Owner.AddChild(e, -1, EAddChildFlags.AUTO_TRANSFORM);
		e.SetLocalTransform(frame);
		e.Update();
		m_aParts.Insert(e);
		return e;
	}

	//------------------------------------------------------------------------------------------------
	protected IEntity SpawnBox(vector center, vector half, ResourceName mat)
	{
		vector m[4];
		Frame(0, 0, 0, 0, m);
		GenericEntity e = CreateBoxEntity(center, half, mat);
		if (!e)
			return null;

		m_Owner.AddChild(e, -1, EAddChildFlags.AUTO_TRANSFORM);
		e.SetLocalTransform(m);
		e.Update();
		m_aParts.Insert(e);
		return e;
	}

	//------------------------------------------------------------------------------------------------
	protected void SpawnBoxChild(IEntity parent, vector center, vector half, ResourceName mat)
	{
		GenericEntity e = CreateBoxEntity(center, half, mat);
		if (!e || !parent)
			return;

		vector ident[4];
		Math3D.MatrixIdentity4(ident);
		parent.AddChild(e, -1, EAddChildFlags.AUTO_TRANSFORM);
		e.SetLocalTransform(ident);
		e.Update();
	}

	//------------------------------------------------------------------------------------------------
	protected GenericEntity CreateBoxEntity(vector c, vector h, ResourceName mat)
	{
		if (!m_Owner)
			return null;

		int numVerts[] = {24};
		int numIndices[] = {36};
		string mats[] = {mat};
		Resource res = MeshObject.Create(1, numVerts, numIndices, mats, MeshObjectFlags.UPDATE_BOUNDBOX);
		if (!res || !res.IsValid())
			return null;

		float x0 = c[0] - h[0];
		float x1 = c[0] + h[0];
		float y0 = c[1] - h[1];
		float y1 = c[1] + h[1];
		float z0 = c[2] - h[2];
		float z1 = c[2] + h[2];

		vector verts[24] = {
			Vector(x0, y0, z0), Vector(x1, y0, z0), Vector(x1, y1, z0), Vector(x0, y1, z0),
			Vector(x1, y0, z1), Vector(x0, y0, z1), Vector(x0, y1, z1), Vector(x1, y1, z1),
			Vector(x0, y0, z1), Vector(x0, y0, z0), Vector(x0, y1, z0), Vector(x0, y1, z1),
			Vector(x1, y0, z0), Vector(x1, y0, z1), Vector(x1, y1, z1), Vector(x1, y1, z0),
			Vector(x0, y1, z0), Vector(x1, y1, z0), Vector(x1, y1, z1), Vector(x0, y1, z1),
			Vector(x0, y0, z1), Vector(x1, y0, z1), Vector(x1, y0, z0), Vector(x0, y0, z0)
		};
		float uvs[48];
		int indices[36];
		for (int f = 0; f < 6; f++)
		{
			int vb = f * 4;
			int ib = f * 6;
			uvs[f * 8 + 0] = 0; uvs[f * 8 + 1] = 0;
			uvs[f * 8 + 2] = 1; uvs[f * 8 + 3] = 0;
			uvs[f * 8 + 4] = 1; uvs[f * 8 + 5] = 1;
			uvs[f * 8 + 6] = 0; uvs[f * 8 + 7] = 1;
			indices[ib + 0] = vb; indices[ib + 1] = vb + 1; indices[ib + 2] = vb + 2;
			indices[ib + 3] = vb; indices[ib + 4] = vb + 2; indices[ib + 5] = vb + 3;
		}

		MeshObject mesh = res.GetResource().ToMeshObject();
		if (!mesh)
			return null;

		mesh.UpdateVerts(0, verts, uvs);
		mesh.UpdateIndices(0, indices);

		GenericEntity e = GenericEntity.Cast(GetGame().SpawnEntity(GenericEntity, m_Owner.GetWorld()));
		if (!e)
			return null;

		m_aRes.Insert(res);
		e.SetObject(mesh, "");
		e.SetVComponentFlags(VCFlags.NOSHADOW | VCFlags.DYNAMICBBOX);
		return e;
	}

	//------------------------------------------------------------------------------------------------
	protected void ShowEntity(IEntity e, bool on)
	{
		if (!e)
			return;

		IEntity c = e.GetChildren();
		while (e)
		{
			if (on)
				e.SetFlags(EntityFlags.VISIBLE);
			else
				e.ClearFlags(EntityFlags.VISIBLE);

			e = c;
			if (c)
				c = c.GetSibling();
		}
	}

	//------------------------------------------------------------------------------------------------
	void Update(float dt)
	{
		if (!m_Flight || !m_Sys || !m_Owner)
			return;

		m_fBlink += dt;
		if (m_fBlink > 1.0)
			m_fBlink -= 1.0;
		bool blinkOn = m_fBlink < 0.5;

		bool dumpOn = m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_FUEL_DUMP);
		bool ackPressed = m_Sys.GetActiveCautions() != 0 && !m_Sys.HasUnackedCaution();

		// Update levers & LEDs
		for (int i = 0; i < RSW_COUNT; i++)
		{
			bool up = IsSwitchUp(i);
			float deg = -LEVER_DEG;
			if (up)
				deg = LEVER_DEG;

			if (Math.AbsFloat(deg - m_aAngleShown[i]) > 0.05 && m_aLever[i])
			{
				m_aAngleShown[i] = deg;
				vector m[4];
				Frame(SwitchX(i), SwitchY(i), PIVOT_Z, deg, m);
				m_aLever[i].SetLocalTransform(m);
				m_aLever[i].Update();
			}

			int led = LampStateFor(i, up, ackPressed);
			int drawState = led;
			if (led == 2 && !blinkOn)
				drawState = 0;

			if (drawState != m_aLedState[i])
			{
				m_aLedState[i] = drawState;
				ShowEntity(m_aLedGreen[i], drawState == 1);
				ShowEntity(m_aLedAmber[i], drawState == 2 || drawState == 3);
			}
		}

		// Guard opens when FUEL DUMP is on or looked at
		float guardTarget = 0.0;
		if (dumpOn || m_bDumpGuardOpen)
			guardTarget = 1.0;
		if (Math.AbsFloat(guardTarget - m_fGuardDumpShown) > 0.01 && m_GuardDump)
		{
			m_fGuardDumpShown = guardTarget;
			vector gm[4];
			Frame(SwitchX(RSW_FUEL_DUMP), SwitchY(RSW_FUEL_DUMP) + 0.0135, 0, -GUARD_DEG * guardTarget, gm);
			m_GuardDump.SetLocalTransform(gm);
			m_GuardDump.Update();
		}

		UpdateLook();

		if (m_iLookedSwitch != m_iHiliteShown && m_Hilite)
		{
			m_iHiliteShown = m_iLookedSwitch;
			if (m_iLookedSwitch == -1)
			{
				ShowEntity(m_Hilite, false);
			}
			else
			{
				vector hm[4];
				Frame(SwitchX(m_iLookedSwitch), SwitchY(m_iLookedSwitch) + 0.006, 0, 0, hm);
				m_Hilite.SetLocalTransform(hm);
				m_Hilite.Update();
				ShowEntity(m_Hilite, true);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsSwitchUp(int i)
	{
		switch (i)
		{
			case RSW_GEN: return m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_GEN_AUTO);
			case RSW_HYD_ISOL: return m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_HYD_ISOL);
			case RSW_ECS_OBOGS: return m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_ECS_OBOGS);
			case RSW_FUEL_DUMP: return m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_FUEL_DUMP);
			case RSW_RADAR: return m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_RADAR_OPR);
			case RSW_EOTS: return m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_EOTS_OPR);
			case RSW_RWR: return m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_RWR_OPR);
			case RSW_CAUT_ACK: return m_Sys.HasUnackedCaution();
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! 0 = off, 1 = green, 2 = amber blinking, 3 = amber steady
	protected int LampStateFor(int i, bool up, bool ackPressed)
	{
		if (i == RSW_HYD_ISOL)
		{
			if (up)
				return 3;
			return 1;
		}
		if (i == RSW_FUEL_DUMP)
		{
			if (up)
				return 2;
			return 0;
		}
		if (i == RSW_CAUT_ACK)
		{
			if (m_Sys.HasUnackedCaution())
				return 2;
			if (ackPressed)
				return 3;
			return 0;
		}
		if (i == RSW_RADAR && up && m_Sys.GetBusVolts() < 200.0)
			return 2;
		if (up)
			return 1;
		return 0;
	}

	//------------------------------------------------------------------------------------------------
	//! Exact camera-ray to right-console panel-plane intersection in jet local space.
	protected void UpdateLook()
	{
		m_iLookedSwitch = -1;
		if (!m_Flight.IsLocalPilot() || !m_Owner)
			return;

		ChimeraCharacter pilot = ChimeraCharacter.Cast(m_Flight.GetActivePilot());
		if (!pilot || !pilot.GetCharacterController() || pilot.GetCharacterController().IsInThirdPersonView())
			return;

		CameraManager cm = GetGame().GetCameraManager();
		if (!cm || !cm.CurrentCamera())
			return;

		vector camM[4];
		cm.CurrentCamera().GetTransform(camM);
		vector oLocal = m_Owner.CoordToLocal(camM[3]);
		vector dLocal = m_Owner.VectorToLocal(camM[2]);

		float denom = vector.Dot(dLocal, RP_Z);
		if (Math.AbsFloat(denom) < 0.001)
			return;

		float t = vector.Dot(RP_O - oLocal, RP_Z) / denom;
		if (t <= 0.05 || t > 2.0)
			return;

		vector hit = oLocal + dLocal * t;
		vector rel = hit - RP_O;
		float px = vector.Dot(rel, RP_X);
		float py = vector.Dot(rel, RP_Y);

		int best = -1;
		float bestD2 = 0.017 * 0.017;
		for (int i = 0; i < RSW_COUNT; i++)
		{
			float dx = px - SwitchX(i);
			float dy = py - (SwitchY(i) + 0.004);
			float d2 = dx * dx + dy * dy;
			if (d2 < bestD2)
			{
				bestD2 = d2;
				best = i;
			}
		}

		m_iLookedSwitch = best;
	}

	//------------------------------------------------------------------------------------------------
	int GetLookedSwitch() { return m_iLookedSwitch; }

	//------------------------------------------------------------------------------------------------
	bool IsDumpGuardOpen() { return m_bDumpGuardOpen; }

	void ToggleDumpGuard() { m_bDumpGuardOpen = !m_bDumpGuardOpen; }

	//! 0 = OFF, 1 = NVG, 2 = DAY
	void SetBacklightMode(int mode)
	{
		m_iBacklightMode = Math.ClampInt(mode, 0, 2);
	}

	int GetBacklightMode() { return m_iBacklightMode; }

	string GetBacklightName()
	{
		if (m_iBacklightMode == 0)
			return "OFF";
		if (m_iBacklightMode == 2)
			return "DAY";
		return "NVG";
	}

	//------------------------------------------------------------------------------------------------
	string GetSwitchLabel(int idx)
	{
		switch (idx)
		{
			case RSW_GEN:
				if (m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_GEN_AUTO))
					return "GEN/AUX: AUTO -> OFF";
				return "GEN/AUX: OFF -> AUTO";
			case RSW_HYD_ISOL:
				if (m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_HYD_ISOL))
					return "HYD B: ISOL -> NORM";
				return "HYD B: NORM -> ISOL";
			case RSW_ECS_OBOGS:
				if (m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_ECS_OBOGS))
					return "ECS/OBOGS: ON -> OFF";
				return "ECS/OBOGS: OFF -> ON";
			case RSW_FUEL_DUMP:
				if (m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_FUEL_DUMP))
					return "DUMPING";
				if (m_bDumpGuardOpen)
					return "GUARD OPEN";
				return "GUARDED";
			case RSW_RADAR:
				if (m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_RADAR_OPR))
					return "RADAR AESA: OPR -> STBY";
				return "RADAR AESA: STBY -> OPR";
			case RSW_EOTS:
				if (m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_EOTS_OPR))
					return "EOTS FLIR: OPR -> STBY";
				return "EOTS FLIR: STBY -> OPR";
			case RSW_RWR:
				if (m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_RWR_OPR))
					return "RWR/EW: OPR -> STBY";
				return "RWR/EW: STBY -> OPR";
			case RSW_CAUT_ACK:
				return "MASTER CAUTION ACK";
		}
		return "";
	}

	//------------------------------------------------------------------------------------------------
	void ActivateSwitch(int idx)
	{
		if (!m_Sys)
			return;

		switch (idx)
		{
			case RSW_GEN: m_Sys.RequestToggleSysFlag(F35R_SystemsManagerComponent.SYS_GEN_AUTO); break;
			case RSW_HYD_ISOL: m_Sys.RequestToggleSysFlag(F35R_SystemsManagerComponent.SYS_HYD_ISOL); break;
			case RSW_ECS_OBOGS: m_Sys.RequestToggleSysFlag(F35R_SystemsManagerComponent.SYS_ECS_OBOGS); break;
			case RSW_FUEL_DUMP: m_Sys.RequestToggleSysFlag(F35R_SystemsManagerComponent.SYS_FUEL_DUMP); break;
			case RSW_RADAR: m_Sys.RequestToggleSysFlag(F35R_SystemsManagerComponent.SYS_RADAR_OPR); break;
			case RSW_EOTS: m_Sys.RequestToggleSysFlag(F35R_SystemsManagerComponent.SYS_EOTS_OPR); break;
			case RSW_RWR: m_Sys.RequestToggleSysFlag(F35R_SystemsManagerComponent.SYS_RWR_OPR); break;
			case RSW_CAUT_ACK: m_Sys.RequestAckCaution(); break;
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Session 2: directional switch command (left-click ON / right-click OFF).
	void ActivateSwitchDir(int idx, bool wantOn)
	{
		if (!m_Sys)
			return;

		if (idx == RSW_CAUT_ACK)
		{
			ActivateSwitch(idx);
			return;
		}

		if (idx == RSW_FUEL_DUMP)
		{
			bool dumping = m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_FUEL_DUMP);
			if (!wantOn)
			{
				if (dumping)
				{
					m_Sys.RequestSetSysFlag(F35R_SystemsManagerComponent.SYS_FUEL_DUMP, false);
					m_bDumpGuardOpen = false;
				}
				else
				{
					m_bDumpGuardOpen = !m_bDumpGuardOpen;
				}
				return;
			}

			if (!m_bDumpGuardOpen)
			{
				m_bDumpGuardOpen = true;
				return;
			}

			if (!dumping)
				m_Sys.RequestSetSysFlag(F35R_SystemsManagerComponent.SYS_FUEL_DUMP, true);
			return;
		}

		int flag = 0;
		switch (idx)
		{
			case RSW_GEN: flag = F35R_SystemsManagerComponent.SYS_GEN_AUTO; break;
			case RSW_HYD_ISOL: flag = F35R_SystemsManagerComponent.SYS_HYD_ISOL; break;
			case RSW_ECS_OBOGS: flag = F35R_SystemsManagerComponent.SYS_ECS_OBOGS; break;
			case RSW_FUEL_DUMP: flag = F35R_SystemsManagerComponent.SYS_FUEL_DUMP; break;
			case RSW_RADAR: flag = F35R_SystemsManagerComponent.SYS_RADAR_OPR; break;
			case RSW_EOTS: flag = F35R_SystemsManagerComponent.SYS_EOTS_OPR; break;
			case RSW_RWR: flag = F35R_SystemsManagerComponent.SYS_RWR_OPR; break;
			default: return;
		}

		if (m_Sys.HasSysFlag(flag) != wantOn)
			m_Sys.RequestSetSysFlag(flag, wantOn);
	}

	//------------------------------------------------------------------------------------------------
	void Destroy()
	{
		bool jetGoing = !m_Owner || m_Owner.IsDeleted();
		if (!jetGoing)
		{
			foreach (IEntity p : m_aParts)
			{
				if (p && !p.IsDeleted())
					SCR_EntityHelper.DeleteEntityAndChildren(p);
			}
		}

		m_aParts.Clear();
		m_aRes.Clear();
		m_aLever.Clear();
		m_aLedGreen.Clear();
		m_aLedAmber.Clear();
		m_aAngleShown.Clear();
		m_aLedState.Clear();
		m_GuardDump = null;
		m_Hilite = null;
	}
}
