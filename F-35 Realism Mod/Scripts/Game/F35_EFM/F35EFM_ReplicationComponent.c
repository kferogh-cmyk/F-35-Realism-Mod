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
		Physics physics = owner.GetPhysics();
		if (!physics)
			return;

		vector mat[4];
		owner.GetWorldTransform(mat);
		float q[4];
		Math3D.MatrixToQuat(mat, q);

		vector vel = physics.GetVelocity();
		vector angVel = physics.GetAngularVelocity();
		F35EFM_TelemetryState t = m_Controller.GetTelemetry();

		// Pack into 7 arguments to stay within Enforce Script's 8-parameter Rpc() limit
		vector qXyz = Vector(q[0], q[1], q[2]);
		vector surfA = Vector(t.m_fNozzleDeg, t.m_fGearAnim01, t.m_fTaileronLDeg);

		if (m_RplComp && m_RplComp.IsMaster())
		{
			Rpc(RpcDo_ReceiveSnapshot, mat[3], vel, angVel, qXyz, q[3], surfA, t.m_fTaileronRDeg);
		}
		else
		{
			// Client-pilot owner routes state to server first (never client-originated Broadcast!)
			Rpc(RpcAsk_SendSnapshot, mat[3], vel, angVel, qXyz, q[3], surfA, t.m_fTaileronRDeg);
		}
	}

	[RplRpc(RplChannel.Unreliable, RplRcver.Server)]
	protected void RpcAsk_SendSnapshot(
		vector pos,
		vector vel,
		vector angVel,
		vector qXyz,
		float qw,
		vector surfA,
		float tailRDeg
	)
	{
		// Server validates finite kinematics before relaying to proxies
		if (!F35EFM_Math.IsFiniteVec(pos) || !F35EFM_Math.IsFiniteVec(vel) || !F35EFM_Math.IsFiniteVec(angVel))
			return;
		if (!F35EFM_Math.IsFiniteVec(qXyz) || !F35EFM_Math.IsFinite(qw))
			return;

		m_vNetPos = pos;
		m_vNetVel = vel;
		m_vNetAngVel = angVel;
		m_fNetQuat[0] = qXyz[0];
		m_fNetQuat[1] = qXyz[1];
		m_fNetQuat[2] = qXyz[2];
		m_fNetQuat[3] = qw;
		m_fNetNozzleDeg = surfA[0];
		m_fNetGearAnim = surfA[1];
		m_fNetTailL = surfA[2];
		m_fNetTailR = tailRDeg;
		m_fSnapshotAgeS = 0.0;
		m_bHasSnapshot = true;

		Rpc(RpcDo_ReceiveSnapshot, pos, vel, angVel, qXyz, qw, surfA, tailRDeg);
	}

	[RplRpc(RplChannel.Unreliable, RplRcver.Broadcast)]
	protected void RpcDo_ReceiveSnapshot(
		vector pos,
		vector vel,
		vector angVel,
		vector qXyz,
		float qw,
		vector surfA,
		float tailRDeg
	)
	{
		if (m_RplComp && m_RplComp.IsOwner())
			return;

		m_vNetPos = pos;
		m_vNetVel = vel;
		m_vNetAngVel = angVel;
		m_fNetQuat[0] = qXyz[0];
		m_fNetQuat[1] = qXyz[1];
		m_fNetQuat[2] = qXyz[2];
		m_fNetQuat[3] = qw;
		m_fNetNozzleDeg = surfA[0];
		m_fNetGearAnim = surfA[1];
		m_fNetTailL = surfA[2];
		m_fNetTailR = tailRDeg;
		m_fSnapshotAgeS = 0.0;
		m_bHasSnapshot = true;
	}

	protected void ExtrapolateRemote(IEntity owner, float dt)
	{
		m_fSnapshotAgeS = F35EFM_Math.Min(m_fSnapshotAgeS + dt, 0.5);
		vector targetPos = m_vNetPos + m_vNetVel * m_fSnapshotAgeS;

		// Angular-velocity dead-reckoning using m_vNetAngVel
		vector targetMat[4];
		Math3D.QuatToMatrix(m_fNetQuat, targetMat);
		F35EFM_Math.IntegrateBasisMatrix(targetMat, m_vNetAngVel, m_fSnapshotAgeS);

		vector curMat[4];
		owner.GetWorldTransform(curMat);

		float blend = F35EFM_Math.Clamp01(dt * 12.0);
		vector newPos = Vector(
			F35EFM_Math.Lerp(curMat[3][0], targetPos[0], blend),
			F35EFM_Math.Lerp(curMat[3][1], targetPos[1], blend),
			F35EFM_Math.Lerp(curMat[3][2], targetPos[2], blend)
		);
		targetMat[3] = newPos;
		owner.SetWorldTransform(targetMat);
		owner.Update();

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
