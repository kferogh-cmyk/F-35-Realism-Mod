//! Clean-room F-35B EFM Layer 5: Owner-authoritative multiplayer replication component.
//! Broadcasts compact kinematics + control surface snapshots from the simulation owner
//! and performs velocity/angular-velocity extrapolation with smooth correction on remote clients.

[ComponentEditorProps(category: "GameScripted/F35_EFM", description: "Owner-authoritative multiplayer snapshot sync for F35EFM")]
class F35EFM_ReplicationComponentClass : ScriptComponentClass
{
}

class F35EFM_ReplicationComponent : ScriptComponent
{
	[Attribute(defvalue: "0.05", desc: "Minimum snapshot broadcast interval (seconds)")]
	protected float m_fSendIntervalS;

	protected F35EFM_ControllerComponent m_Controller;
	protected RplComponent m_RplComp;
	protected Physics m_Physics;
	protected float m_fSendAccumS;

	// Remote dead-reckoning state
	protected vector m_vNetPos;
	protected vector m_vNetVel;
	protected vector m_vNetAngVel;
	protected float m_fNetQuat[4];
	protected float m_fNetNozzleDeg;
	protected float m_fNetGearAnim;
	protected float m_fNetTailL;
	protected float m_fNetTailR;
	protected bool m_bHasSnapshot;
	protected float m_fSnapshotAgeS;

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		m_fSendAccumS = 0.0;
		m_vNetPos = vector.Zero;
		m_vNetVel = vector.Zero;
		m_vNetAngVel = vector.Zero;
		m_fNetQuat[0] = 0.0;
		m_fNetQuat[1] = 0.0;
		m_fNetQuat[2] = 0.0;
		m_fNetQuat[3] = 1.0;
		m_fNetNozzleDeg = 0.0;
		m_fNetGearAnim = 1.0;
		m_fNetTailL = 0.0;
		m_fNetTailR = 0.0;
		m_bHasSnapshot = false;
		m_fSnapshotAgeS = 0.0;

		SetEventMask(owner, EntityEvent.INIT | EntityEvent.FRAME);
	}

	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);
		m_Controller = F35EFM_ControllerComponent.Cast(owner.FindComponent(F35EFM_ControllerComponent));
		m_RplComp = RplComponent.Cast(owner.FindComponent(RplComponent));
		m_Physics = owner.GetPhysics();
	}

	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (!owner || !m_RplComp || !m_Controller)
			return;

		if (m_RplComp.IsOwner())
		{
			m_fSendAccumS += timeSlice;
			if (m_fSendAccumS >= F35EFM_Math.Max(m_fSendIntervalS, 0.033))
			{
				m_fSendAccumS = 0.0;
				BroadcastOwnerSnapshot(owner);
			}
		}
		else if (m_bHasSnapshot)
		{
			ExtrapolateRemote(owner, timeSlice);
		}
	}

	protected void BroadcastOwnerSnapshot(IEntity owner)
	{
		if (!m_Physics)
			m_Physics = owner.GetPhysics();
		if (!m_Physics)
			return;

		vector mat[4];
		owner.GetWorldTransform(mat);
		float q[4];
		Math3D.MatrixToQuat(mat, q);

		vector vel = m_Physics.GetVelocity();
		vector angVel = m_Physics.GetAngularVelocity();
		F35EFM_TelemetryState t = m_Controller.GetTelemetry();

		Rpc(
			RpcDo_ReceiveSnapshot,
			mat[3],
			vel,
			angVel,
			q[0], q[1], q[2], q[3],
			t.m_fNozzleDeg,
			t.m_fGearAnim01,
			t.m_fTaileronLDeg,
			t.m_fTaileronRDeg
		);
	}

	[RplRpc(RplChannel.Unreliable, RplRcver.Broadcast)]
	protected void RpcDo_ReceiveSnapshot(
		vector pos,
		vector vel,
		vector angVel,
		float qx,
		float qy,
		float qz,
		float qw,
		float nozzleDeg,
		float gearAnim01,
		float tailLDeg,
		float tailRDeg
	)
	{
		if (m_RplComp && m_RplComp.IsOwner())
			return;

		m_vNetPos = pos;
		m_vNetVel = vel;
		m_vNetAngVel = angVel;
		m_fNetQuat[0] = qx;
		m_fNetQuat[1] = qy;
		m_fNetQuat[2] = qz;
		m_fNetQuat[3] = qw;
		m_fNetNozzleDeg = nozzleDeg;
		m_fNetGearAnim = gearAnim01;
		m_fNetTailL = tailLDeg;
		m_fNetTailR = tailRDeg;
		m_fSnapshotAgeS = 0.0;
		m_bHasSnapshot = true;
	}

	protected void ExtrapolateRemote(IEntity owner, float dt)
	{
		m_fSnapshotAgeS = F35EFM_Math.Min(m_fSnapshotAgeS + dt, 0.5);
		vector targetPos = m_vNetPos + m_vNetVel * m_fSnapshotAgeS;

		vector curMat[4];
		owner.GetWorldTransform(curMat);
		vector targetMat[4];
		Math3D.QuatToMatrix(m_fNetQuat, targetMat);

		float blend = F35EFM_Math.Clamp01(dt * 10.0);
		vector newPos = Vector(
			F35EFM_Math.Lerp(curMat[3][0], targetPos[0], blend),
			F35EFM_Math.Lerp(curMat[3][1], targetPos[1], blend),
			F35EFM_Math.Lerp(curMat[3][2], targetPos[2], blend)
		);
		targetMat[3] = newPos;
		owner.SetWorldTransform(targetMat);

		if (m_Controller)
		{
			F35EFM_TelemetryState t = m_Controller.GetTelemetry();
			if (t)
			{
				t.m_fNozzleDeg = m_fNetNozzleDeg;
				t.m_fGearAnim01 = m_fNetGearAnim;
				t.m_fTaileronLDeg = m_fNetTailL;
				t.m_fTaileronRDeg = m_fNetTailR;
			}
		}
	}
}
