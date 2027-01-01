//------------------------------------------------------------------------------------------------
[ComponentEditorProps(category: "F35R/Weapons", description: "F-35B external drop tanks (2x 460-gal cylindrical vs 2x 460-gal faceted stealth LO tanks) with fuel transfer, procedural 3D meshes, and in-flight jettison.")]
class F35R_DropTankComponentClass : ScriptComponentClass
{
}

//------------------------------------------------------------------------------------------------
//! Replicated external drop tanks for the DCS F-35B:
//!  - TANK_NONE (0): clean wings (+0 kg, +0 CD0, +0.00 m^2 RCS)
//!  - TANK_NORMAL_460 (1): 2x 460-gal cylindrical tanks (270 kg dry, 2,800 kg fuel, +0.0136 CD0, +3.60 m^2 RCS)
//!  - TANK_STEALTH_460 (2): 2x 460-gal faceted RAM tanks (310 kg dry, 2,760 kg fuel, +0.0092 CD0, +0.36 m^2 RCS)
//------------------------------------------------------------------------------------------------
class F35R_DropTankComponent : ScriptComponent
{
	static const int TANK_NONE = 0;
	static const int TANK_NORMAL_460 = 1;
	static const int TANK_STEALTH_460 = 2;

	static const float TRANSFER_RATE_KGS = 12.0;
	static const ResourceName MAT_NORMAL = "{6E394DE981FE6BD3}Assets/Vehicles/COC_F35B/Data/COC_F35_Body.emat";
	static const ResourceName MAT_STEALTH = "{6F4D294F788A3A8C}Assets/Vehicles/COC_F35B/Cockpit/COC_F35_LedOff.emat";

	[RplProp(onRplName: "OnTankStateChanged")]
	protected int m_iTankMode;

	[RplProp()]
	protected float m_fExtFuelKg;

	protected F35EFM_ControllerComponent m_Efm;
	protected RplComponent m_Rpl;
	protected float m_fTransferAccum;

	// Local-only procedural 3D tank meshes (never on dedicated servers)
	protected ref array<IEntity> m_aTankEnts = {};
	protected ref array<ref Resource> m_aTankRes = {};
	protected int m_iBuiltMode = -1;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		m_Efm = F35EFM_ControllerComponent.Cast(owner.FindComponent(F35EFM_ControllerComponent));
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));

		if (IsAuthority())
			SetEventMask(owner, EntityEvent.FRAME);

		OnTankStateChanged();
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		ClearVisuals(owner);
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (!IsAuthority())
			return;

		if (m_iTankMode != TANK_NONE && !m_Efm)
		{
			return;
		}

		m_fTransferAccum += Math.Min(timeSlice, 0.25);
		if (m_fTransferAccum < 0.1)
			return;

		float dt = m_fTransferAccum;
		m_fTransferAccum = 0.0;

		if (m_iTankMode != TANK_NONE && m_Efm)
		{
			float halfMass = GetTotalTankMassKg() * 0.5;
			float halfCd = GetTotalTankDragCD0() * 0.5;
			m_Efm.SetStoreAttached(2, true, halfMass, halfCd);
			m_Efm.SetStoreAttached(8, true, halfMass, halfCd);
		}
		else if (m_Efm)
		{
			m_Efm.SetStoreAttached(2, false, 0.0, 0.0);
			m_Efm.SetStoreAttached(8, false, 0.0, 0.0);
		}

		if (m_iTankMode == TANK_NONE || m_fExtFuelKg <= 0.01 || !m_Efm)
			return;

		float maxInternal = m_Efm.GetMaxInternalFuelKg();
		F35EFM_TelemetryState dtTel = m_Efm.GetTelemetry();
		float curInternal = 0.0;
		if (dtTel)
			curInternal = dtTel.m_fFuelKg;
		float space = maxInternal - curInternal;
		if (space > 5.0)
		{
			float moveKg = Math.Min(Math.Min(TRANSFER_RATE_KGS * dt, m_fExtFuelKg), space);
			float before = m_fExtFuelKg;
			float added = m_Efm.TransferExternalFuelKg(moveKg);
			m_fExtFuelKg = Math.Max(0.0, m_fExtFuelKg - added);

			if (Math.Floor(before / 20.0) != Math.Floor(m_fExtFuelKg / 20.0))
				Replication.BumpMe();
		}
	}

	//------------------------------------------------------------------------------------------------
	// Server-Authoritative RPCs
	//------------------------------------------------------------------------------------------------
	void RequestCycleTankMode()
	{
		if (IsAuthority())
		{
			ServerCycleTankMode();
			return;
		}

		Rpc(RpcAsk_CycleTankMode);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_CycleTankMode()
	{
		ServerCycleTankMode();
	}

	protected void ServerCycleTankMode()
	{
		if (!m_Efm)
			return;
		F35EFM_TelemetryState cTel = m_Efm.GetTelemetry();
		if (!cTel || !cTel.m_bWeightOnWheels || cTel.m_fTASMs * 3.6 > 5.0)
			return;

		m_iTankMode = (m_iTankMode + 1) % 3;
		m_fExtFuelKg = GetExternalMaxFuelKg();
		bool mounted = m_iTankMode != TANK_NONE;
		float hMass = 0.0;
		float hCd = 0.0;
		if (mounted)
		{
			hMass = GetTotalTankMassKg() * 0.5;
			hCd = GetTotalTankDragCD0() * 0.5;
		}
		m_Efm.SetStoreAttached(2, mounted, hMass, hCd);
		m_Efm.SetStoreAttached(8, mounted, hMass, hCd);
		Replication.BumpMe();
		OnTankStateChanged();
	}

	//------------------------------------------------------------------------------------------------
	void RequestJettisonTanks()
	{
		if (IsAuthority())
		{
			ServerJettisonTanks();
			return;
		}

		Rpc(RpcAsk_JettisonTanks);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_JettisonTanks()
	{
		ServerJettisonTanks();
	}

	protected void ServerJettisonTanks()
	{
		if (m_iTankMode == TANK_NONE)
			return;

		m_iTankMode = TANK_NONE;
		m_fExtFuelKg = 0.0;
		if (m_Efm)
		{
			m_Efm.SetStoreAttached(2, false, 0.0, 0.0);
			m_Efm.SetStoreAttached(8, false, 0.0, 0.0);
		}
		Replication.BumpMe();
		OnTankStateChanged();
	}

	//------------------------------------------------------------------------------------------------
	//! Server helper: refill mounted external drop tanks during ground service/rearm.
	void ServerRefillExternalFuel()
	{
		if (!IsAuthority() || m_iTankMode == TANK_NONE)
			return;

		m_fExtFuelKg = GetExternalMaxFuelKg();
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	// Procedural 3D Underwing Drop Tank Meshes (local client visuals only)
	//------------------------------------------------------------------------------------------------
	protected void OnTankStateChanged()
	{
		if (System.IsConsoleApp())
			return;

		if (m_iBuiltMode == m_iTankMode)
			return;

		IEntity owner = GetOwner();
		if (!owner)
			return;

		int prevMode = m_iBuiltMode;
		ClearVisuals(owner);
		m_iBuiltMode = m_iTankMode;

		if (prevMode > TANK_NONE && m_iTankMode == TANK_NONE && m_Efm && m_Efm.IsLocalPlayerPilot())
		{
			SoundComponent snd = COC_F35_Audio.FindSound(owner);
			if (snd)
				snd.SoundEvent("SOUND_COC_F35_SW_TOGGLE");

			SCR_CameraShakeManagerComponent.AddCameraShake(0.08, 0.09, 0.01, 0.05, 0.25);
		}

		if (m_iTankMode == TANK_NONE)
			return;

		bool stealth = (m_iTankMode == TANK_STEALTH_460);
		SpawnTankMesh(owner, Vector(-2.25, 2.02, 0.35), stealth);
		SpawnTankMesh(owner, Vector(2.25, 2.02, 0.35), stealth);
	}

	//------------------------------------------------------------------------------------------------
	protected void SpawnTankMesh(IEntity owner, vector localPos, bool stealth)
	{
		if (stealth)
			SpawnFacetedStealthTank(owner, localPos);
		else
			SpawnCylindricalTank(owner, localPos);
	}

	//------------------------------------------------------------------------------------------------
	protected void FinalizeTankEntity(IEntity owner, vector localPos, Resource res, MeshObject mesh)
	{
		GenericEntity e = GenericEntity.Cast(GetGame().SpawnEntity(GenericEntity, owner.GetWorld()));
		if (!e)
			return;

		m_aTankRes.Insert(res);
		m_aTankEnts.Insert(e);
		e.SetObject(mesh, "");
		e.SetVComponentFlags(VCFlags.NOSHADOW | VCFlags.DYNAMICBBOX);
		owner.AddChild(e, -1, EAddChildFlags.AUTO_TRANSFORM);
		vector lm[4];
		Math3D.MatrixIdentity4(lm);
		lm[3] = localPos;
		e.SetLocalTransform(lm);
		e.Update();
	}

	//------------------------------------------------------------------------------------------------
	//! 8-sided cylindrical 460-gal external drop tank + pylon strut (high RCS).
	protected void SpawnCylindricalTank(IEntity owner, vector localPos)
	{
		int numVerts[] = {26};
		int numIndices[] = {132};
		string mats[] = {MAT_NORMAL};
		Resource res = MeshObject.Create(1, numVerts, numIndices, mats, MeshObjectFlags.UPDATE_BOUNDBOX);
		if (!res || !res.IsValid())
			return;

		vector verts[26];
		float uvs[52];
		int indices[132];

		float halfLen = 2.20;
		float noseLen = 0.85;
		float rad = 0.34;
		verts[0] = Vector(0, 0, halfLen + noseLen);
		verts[1] = Vector(0, 0, -(halfLen + noseLen));

		for (int i = 0; i < 8; i++)
		{
			float ang = (Math.PI2 * i) / 8.0;
			float cx = Math.Cos(ang) * rad;
			float cy = Math.Sin(ang) * rad;
			verts[2 + i] = Vector(cx, cy, halfLen * 0.55);
			verts[10 + i] = Vector(cx, cy, -halfLen * 0.55);
		}

		float pw = 0.08;
		float ph = 0.42;
		float pl = 0.90;
		verts[18] = Vector(-pw, rad * 0.7, pl);
		verts[19] = Vector(pw, rad * 0.7, pl);
		verts[20] = Vector(pw, rad * 0.7, -pl);
		verts[21] = Vector(-pw, rad * 0.7, -pl);
		verts[22] = Vector(-pw * 0.8, rad * 0.7 + ph, pl * 0.8);
		verts[23] = Vector(pw * 0.8, rad * 0.7 + ph, pl * 0.8);
		verts[24] = Vector(pw * 0.8, rad * 0.7 + ph, -pl * 0.8);
		verts[25] = Vector(-pw * 0.8, rad * 0.7 + ph, -pl * 0.8);

		int idx = 0;
		for (int s = 0; s < 8; s++)
		{
			int sn = (s + 1) % 8;
			int f0 = 2 + s;
			int f1 = 2 + sn;
			int r0 = 10 + s;
			int r1 = 10 + sn;
			indices[idx++] = 0; indices[idx++] = f0; indices[idx++] = f1;
			indices[idx++] = f0; indices[idx++] = r0; indices[idx++] = f1;
			indices[idx++] = f1; indices[idx++] = r0; indices[idx++] = r1;
			indices[idx++] = 1; indices[idx++] = r1; indices[idx++] = r0;
		}

		int py = 18;
		indices[idx++] = py + 0; indices[idx++] = py + 4; indices[idx++] = py + 7;
		indices[idx++] = py + 0; indices[idx++] = py + 7; indices[idx++] = py + 3;
		indices[idx++] = py + 1; indices[idx++] = py + 2; indices[idx++] = py + 6;
		indices[idx++] = py + 1; indices[idx++] = py + 6; indices[idx++] = py + 5;
		indices[idx++] = py + 0; indices[idx++] = py + 1; indices[idx++] = py + 5;
		indices[idx++] = py + 0; indices[idx++] = py + 5; indices[idx++] = py + 4;
		indices[idx++] = py + 3; indices[idx++] = py + 7; indices[idx++] = py + 6;
		indices[idx++] = py + 3; indices[idx++] = py + 6; indices[idx++] = py + 2;
		indices[idx++] = py + 4; indices[idx++] = py + 5; indices[idx++] = py + 6;
		indices[idx++] = py + 4; indices[idx++] = py + 6; indices[idx++] = py + 7;
		indices[idx++] = py + 0; indices[idx++] = py + 3; indices[idx++] = py + 2;
		indices[idx++] = py + 0; indices[idx++] = py + 2; indices[idx++] = py + 1;

		MeshObject mesh = res.GetResource().ToMeshObject();
		if (!mesh)
			return;

		mesh.UpdateVerts(0, verts, uvs);
		mesh.UpdateIndices(0, indices);
		FinalizeTankEntity(owner, localPos, res, mesh);
	}

	//------------------------------------------------------------------------------------------------
	//! 4-sided chined diamond-faceted LO RAM stealth 460-gal drop tank + fairing pylon.
	protected void SpawnFacetedStealthTank(IEntity owner, vector localPos)
	{
		int numVerts[] = {18};
		int numIndices[] = {84};
		string mats[] = {MAT_STEALTH};
		Resource res = MeshObject.Create(1, numVerts, numIndices, mats, MeshObjectFlags.UPDATE_BOUNDBOX);
		if (!res || !res.IsValid())
			return;

		vector verts[18];
		float uvs[36];
		int indices[84];

		float halfLen = 2.30;
		float noseLen = 1.05;
		float radX = 0.39;
		float radY = 0.25;
		verts[0] = Vector(0, 0, halfLen + noseLen);
		verts[1] = Vector(0, 0, -(halfLen + noseLen));

		for (int i = 0; i < 4; i++)
		{
			float ang = (Math.PI2 * i) / 4.0 + Math.PI * 0.25;
			float cx = Math.Cos(ang) * radX;
			float cy = Math.Sin(ang) * radY;
			verts[2 + i] = Vector(cx, cy, halfLen * 0.55);
			verts[6 + i] = Vector(cx, cy, -halfLen * 0.55);
		}

		float pw = 0.08;
		float ph = 0.42;
		float pl = 0.90;
		verts[10] = Vector(-pw, radY * 0.7, pl);
		verts[11] = Vector(pw, radY * 0.7, pl);
		verts[12] = Vector(pw, radY * 0.7, -pl);
		verts[13] = Vector(-pw, radY * 0.7, -pl);
		verts[14] = Vector(-pw * 0.8, radY * 0.7 + ph, pl * 0.8);
		verts[15] = Vector(pw * 0.8, radY * 0.7 + ph, pl * 0.8);
		verts[16] = Vector(pw * 0.8, radY * 0.7 + ph, -pl * 0.8);
		verts[17] = Vector(-pw * 0.8, radY * 0.7 + ph, -pl * 0.8);

		int idx = 0;
		for (int s = 0; s < 4; s++)
		{
			int sn = (s + 1) % 4;
			int f0 = 2 + s;
			int f1 = 2 + sn;
			int r0 = 6 + s;
			int r1 = 6 + sn;
			indices[idx++] = 0; indices[idx++] = f0; indices[idx++] = f1;
			indices[idx++] = f0; indices[idx++] = r0; indices[idx++] = f1;
			indices[idx++] = f1; indices[idx++] = r0; indices[idx++] = r1;
			indices[idx++] = 1; indices[idx++] = r1; indices[idx++] = r0;
		}

		int py = 10;
		indices[idx++] = py + 0; indices[idx++] = py + 4; indices[idx++] = py + 7;
		indices[idx++] = py + 0; indices[idx++] = py + 7; indices[idx++] = py + 3;
		indices[idx++] = py + 1; indices[idx++] = py + 2; indices[idx++] = py + 6;
		indices[idx++] = py + 1; indices[idx++] = py + 6; indices[idx++] = py + 5;
		indices[idx++] = py + 0; indices[idx++] = py + 1; indices[idx++] = py + 5;
		indices[idx++] = py + 0; indices[idx++] = py + 5; indices[idx++] = py + 4;
		indices[idx++] = py + 3; indices[idx++] = py + 7; indices[idx++] = py + 6;
		indices[idx++] = py + 3; indices[idx++] = py + 6; indices[idx++] = py + 2;
		indices[idx++] = py + 4; indices[idx++] = py + 5; indices[idx++] = py + 6;
		indices[idx++] = py + 4; indices[idx++] = py + 6; indices[idx++] = py + 7;
		indices[idx++] = py + 0; indices[idx++] = py + 3; indices[idx++] = py + 2;
		indices[idx++] = py + 0; indices[idx++] = py + 2; indices[idx++] = py + 1;

		MeshObject mesh = res.GetResource().ToMeshObject();
		if (!mesh)
			return;

		mesh.UpdateVerts(0, verts, uvs);
		mesh.UpdateIndices(0, indices);
		FinalizeTankEntity(owner, localPos, res, mesh);
	}

	//------------------------------------------------------------------------------------------------
	protected void ClearVisuals(IEntity owner)
	{
		bool jetGoing = !owner || owner.IsDeleted();
		if (!jetGoing)
		{
			foreach (IEntity e : m_aTankEnts)
			{
				if (e && !e.IsDeleted())
					SCR_EntityHelper.DeleteEntityAndChildren(e);
			}
		}

		m_aTankEnts.Clear();
		m_aTankRes.Clear();
		m_iBuiltMode = -1;
	}

	//------------------------------------------------------------------------------------------------
	// Public Getters
	//------------------------------------------------------------------------------------------------
	int GetTankMode() { return m_iTankMode; }
	bool HasTanks() { return m_iTankMode != TANK_NONE; }
	float GetExternalFuelKg() { return m_fExtFuelKg; }

	string GetTankModeName()
	{
		if (m_iTankMode == TANK_NORMAL_460)
			return "2x NORM 460G";
		if (m_iTankMode == TANK_STEALTH_460)
			return "2x STLTH 460G";
		return "NONE";
	}

	float GetExternalMaxFuelKg()
	{
		if (m_iTankMode == TANK_NORMAL_460)
			return 2800.0;
		if (m_iTankMode == TANK_STEALTH_460)
			return 2760.0;
		return 0.0;
	}

	float GetTotalTankMassKg()
	{
		if (m_iTankMode == TANK_NORMAL_460)
			return 270.0 + m_fExtFuelKg;
		if (m_iTankMode == TANK_STEALTH_460)
			return 310.0 + m_fExtFuelKg;
		return 0.0;
	}

	float GetTotalTankDragCD0()
	{
		if (m_iTankMode == TANK_NORMAL_460)
			return 0.0136;
		if (m_iTankMode == TANK_STEALTH_460)
			return 0.0092;
		return 0.0;
	}

	float GetTotalTankRcsM2()
	{
		if (m_iTankMode == TANK_NORMAL_460)
			return 3.60; // 2x cylindrical tanks (+1.80 m^2 each)
		if (m_iTankMode == TANK_STEALTH_460)
			return 0.36; // 2x faceted LO RAM tanks (+0.18 m^2 each)
		return 0.0;
	}

	protected bool IsAuthority() { return !m_Rpl || m_Rpl.IsMaster(); }
}
