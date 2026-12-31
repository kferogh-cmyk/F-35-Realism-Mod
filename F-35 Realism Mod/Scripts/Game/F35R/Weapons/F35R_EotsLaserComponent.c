//------------------------------------------------------------------------------------------------
[ComponentEditorProps(category: "F35R/Weapons", description: "F-35B EOTS live FLIR camera/palette (GTG Thermal), zoom/area-stab, own-ship self-lasing & SOFLAM 4-digit tracker, and ballistic CCIP/CCRP solver.")]
class F35R_EotsLaserComponentClass : ScriptComponentClass
{
}

//------------------------------------------------------------------------------------------------
//! Integrates GTG Thermal Framework palettes and SOFLAM Integration Core 4-digit buddy-lasing
//! (plus own-ship EOTS self-lasing) with the live EOTS RenderTarget feed on the PCD, GBU-12
//! guidance, and Gen III HMDS CCIP/CCRP cues.
//------------------------------------------------------------------------------------------------
class F35R_EotsLaserComponent : ScriptComponent
{
	protected static const float POLL_INTERVAL_S = 0.25; // 4 Hz target-registry query
	protected static const vector EOTS_LOCAL_POS = "0 1.35 8.2"; // Chin faceted sapphire housing

	protected COC_F35_FlightComponent m_Flight;
	protected F35R_ElectricalBusComponent m_Bus;
	protected F35R_SystemsManagerComponent m_Sys;
	protected F35R_FlightModelComponent m_FM;
	protected RplComponent m_Rpl;

	protected float m_fPollAccum;
	protected bool m_bHasLaserSpot;
	protected bool m_bSelfLaseRegistered;
	protected vector m_vLaserSpotPos;
	protected float m_fLaserRangeM;
	protected int m_iPalette; // 0=WHOT, 1=BHOT, 2=IRON, 3=RAIN
	protected int m_iZoomLevel; // 0=WIDE (32 deg), 1=MED (12 deg), 2=NARROW (4.5 deg)
	protected int m_iTrackMode; // 0=SNOWPLOW, 1=AREA STAB, 2=LSR SLAVE
	protected vector m_vStabPoint;
	protected vector m_vAimPoint;
	protected float m_fAimRangeM;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		m_Flight = COC_F35_FlightComponent.Cast(owner.FindComponent(COC_F35_FlightComponent));
		m_Bus = F35R_ElectricalBusComponent.Cast(owner.FindComponent(F35R_ElectricalBusComponent));
		m_Sys = F35R_SystemsManagerComponent.Cast(owner.FindComponent(F35R_SystemsManagerComponent));
		m_FM = F35R_FlightModelComponent.Cast(owner.FindComponent(F35R_FlightModelComponent));
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));

		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (m_bSelfLaseRegistered && m_Rpl)
		{
			GTG_SOFLAM_LaserTargetManager mgr = GTG_SOFLAM_LaserTargetManager.GetInstance();
			if (mgr)
				mgr.RemoveTarget(m_Rpl.Id());
			m_bSelfLaseRegistered = false;
		}

		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		m_fPollAccum += Math.Min(timeSlice, 0.25);
		if (m_fPollAccum < POLL_INTERVAL_S)
			return;

		m_fPollAccum = 0.0;
		PollLaserSpot(owner);
	}

	//------------------------------------------------------------------------------------------------
	protected vector TraceEotsAimPoint(IEntity owner, vector camOrigin, vector camDir)
	{
		BaseWorld world = owner.GetWorld();
		if (!world)
			return camOrigin + camDir * 2500.0;

		float maxDist = 8000.0;
		TraceParam tp = new TraceParam();
		tp.Start = camOrigin;
		tp.End = camOrigin + camDir * maxDist;
		tp.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		tp.Exclude = owner;
		float frac = world.TraceMove(tp, null);
		if (frac < 1.0 && frac > 0.001)
			return tp.Start + (tp.End - tp.Start) * frac;

		return camOrigin + camDir * 2500.0;
	}

	//------------------------------------------------------------------------------------------------
	protected void PollLaserSpot(IEntity owner)
	{
		m_bHasLaserSpot = false;
		m_fLaserRangeM = 0.0;

		if (!owner || !m_Bus || !m_Sys)
			return;

		vector origin = owner.GetOrigin();
		vector camOrigin = owner.CoordToParent(EOTS_LOCAL_POS);
		// -12 deg snowplow line of sight below aircraft nose
		vector localDir = Vector(0.0, -0.20791, 0.97815);
		vector snowplowDir = owner.VectorToParent(localDir).Normalized();

		bool destroyed = m_Flight && m_Flight.IsDestroyed();
		bool powered = m_Bus.IsAvionicsPowered() && m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_EOTS_OPR) && !destroyed;
		GTG_SOFLAM_LaserTargetManager mgr = GTG_SOFLAM_LaserTargetManager.GetInstance();

		if (!powered)
		{
			if (m_bSelfLaseRegistered && mgr && m_Rpl)
			{
				mgr.RemoveTarget(m_Rpl.Id());
				m_bSelfLaseRegistered = false;
			}
			m_vAimPoint = camOrigin + snowplowDir * 2500.0;
			m_fAimRangeM = 2500.0;
			return;
		}

		bool selfLaseCmd = m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_EOTS_LASE);
		if (selfLaseCmd)
		{
			vector selfPos;
			if (m_iTrackMode == 1)
				selfPos = m_vStabPoint;
			else
				selfPos = TraceEotsAimPoint(owner, camOrigin, snowplowDir);

			if (mgr && m_Rpl)
			{
				mgr.UpdateTarget(m_Rpl.Id(), selfPos, GetLaserCodeString());
				m_bSelfLaseRegistered = true;
			}

			m_bHasLaserSpot = true;
			m_vLaserSpotPos = selfPos;
			m_fLaserRangeM = vector.Distance(origin, selfPos);
			m_vAimPoint = selfPos;
			m_fAimRangeM = vector.Distance(camOrigin, selfPos);
			return;
		}

		// Not self-lasing: remove own registration if active
		if (m_bSelfLaseRegistered && mgr && m_Rpl)
		{
			mgr.RemoveTarget(m_Rpl.Id());
			m_bSelfLaseRegistered = false;
		}

		// Check external SOFLAM buddy laser spot matching our 4-digit code
		if (mgr)
		{
			GTG_SOFLAM_LaserTarget tgt = mgr.GetClosestTargetByCode(GetLaserCodeString(), origin);
			if (tgt)
			{
				m_bHasLaserSpot = true;
				m_vLaserSpotPos = tgt.GetPosition();
				m_fLaserRangeM = vector.Distance(origin, m_vLaserSpotPos);
			}
		}

		if (m_bHasLaserSpot)
		{
			m_iTrackMode = 2;
			m_vAimPoint = m_vLaserSpotPos;
		}
		else if (m_iTrackMode == 1)
		{
			m_vAimPoint = m_vStabPoint;
		}
		else
		{
			m_iTrackMode = 0;
			m_vAimPoint = TraceEotsAimPoint(owner, camOrigin, snowplowDir);
		}

		m_fAimRangeM = vector.Distance(camOrigin, m_vAimPoint);
	}

	//------------------------------------------------------------------------------------------------
	//! Computes the orthonormal world transform of the chin EOTS camera aimed at `m_vAimPoint`.
	bool ComputeCameraTransform(out vector mat[4])
	{
		IEntity owner = GetOwner();
		if (!owner)
			return false;

		vector camOrigin = owner.CoordToParent(EOTS_LOCAL_POS);
		vector fwd = m_vAimPoint - camOrigin;
		float len = fwd.Length();
		if (len < 1.0)
			fwd = owner.VectorToParent(Vector(0.0, -0.20791, 0.97815)).Normalized();
		else
			fwd = fwd * (1.0 / len);

		vector refUp = vector.Up;
		if (Math.AbsFloat(vector.Dot(fwd, refUp)) > 0.96)
			refUp = owner.VectorToParent(vector.Forward);

		vector right = SCR_Math3D.Cross(refUp, fwd).Normalized();
		vector up = SCR_Math3D.Cross(fwd, right).Normalized();

		mat[0] = right;
		mat[1] = up;
		mat[2] = fwd;
		mat[3] = camOrigin;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	// GTG Thermal Palette, Zoom & Track Controls
	//------------------------------------------------------------------------------------------------
	void CycleThermalPalette()
	{
		m_iPalette = (m_iPalette + 1) % 4;
		GTG_SOFLAM_VisionShared.SetPalette(m_iPalette);
	}

	void CycleZoom()
	{
		m_iZoomLevel = (m_iZoomLevel + 1) % 3;
	}

	void ToggleAreaStab()
	{
		if (m_iTrackMode == 1)
		{
			m_iTrackMode = 0;
		}
		else
		{
			m_iTrackMode = 1;
			m_vStabPoint = m_vAimPoint;
		}
	}

	int GetThermalPalette()
	{
		return m_iPalette;
	}

	string GetThermalPaletteName()
	{
		switch (m_iPalette)
		{
			case 0: return "WHOT";
			case 1: return "BHOT";
			case 2: return "IRON";
			case 3: return "RAIN";
		}
		return "WHOT";
	}

	ResourceName GetThermalFilterMaterial()
	{
		switch (m_iPalette)
		{
			case 0: return "{BE5BF5F49B9544CC}Assets/Thermal/GTG_ThermalFilter_WhiteAsHot.emat";
			case 1: return "{2BDD50A164A96463}Assets/Thermal/GTG_ThermalFilter_BlackAsHot.emat";
			case 2: return "{6A48B5D000000231}Assets/Thermal/GTG_ThermalFilter_Ironbow_Wide.emat";
			case 3: return "{6A48B5D000000241}Assets/Thermal/GTG_ThermalFilter_Rainbow_Wide.emat";
		}
		return "{BE5BF5F49B9544CC}Assets/Thermal/GTG_ThermalFilter_WhiteAsHot.emat";
	}

	float GetZoomFovDeg()
	{
		if (m_iZoomLevel == 1)
			return 12.0;
		if (m_iZoomLevel == 2)
			return 4.5;
		return 32.0;
	}

	string GetZoomLabel()
	{
		if (m_iZoomLevel == 1)
			return "MED";
		if (m_iZoomLevel == 2)
			return "NAR";
		return "WID";
	}

	string GetTrackModeName()
	{
		if (m_iTrackMode == 1)
			return "STAB";
		if (m_iTrackMode == 2)
			return "SLAVE";
		return "SNW";
	}

	bool IsSelfLasing()
	{
		return m_bSelfLaseRegistered;
	}

	//------------------------------------------------------------------------------------------------
	// Ballistic CCIP & CCRP Solvers (matches COC_F35_GuidedStore.FlyBomb drag 0.00008/m)
	//------------------------------------------------------------------------------------------------
	bool ComputeBombCcip(out vector impactPos, out float tofS)
	{
		impactPos = vector.Zero;
		tofS = 0.0;

		if (!m_Flight || !m_Flight.GetOwner() || m_Flight.m_bWeightOnWheels)
			return false;

		IEntity owner = m_Flight.GetOwner();
		BaseWorld world = owner.GetWorld();
		if (!world)
			return false;

		vector vel = m_Flight.GetVelocity();
		if (vel.Length() < 25.0)
			return false;

		float slTempC = 15.0;
		float slPressPa = 101325.0;
		if (m_FM)
			m_FM.ResolveEnvironment(world, slTempC, slPressPa);

		vector pos = owner.GetOrigin();
		float dt = 0.2;
		for (int i = 0; i < 150; i++)
		{
			vector prevPos = pos;
			float surfY = world.GetSurfaceY(pos[0], pos[2]);
			float agl = Math.Max(pos[1] - surfY, 0.0);
			vector wind = F35R_Atmosphere.GetWorldWindVector(world, agl, pos[1]);
			float sigma = F35R_Atmosphere.GetDensityRatio(pos[1], slTempC, slPressPa);
			vector vRel = vel - wind;
			float spdRel = vRel.Length();
			vel = vel + Vector(0, -9.81, 0) * dt - vRel * (0.00008 * sigma * spdRel * dt);
			pos = pos + vel * dt;

			float nextSurfY = world.GetSurfaceY(pos[0], pos[2]);
			if (pos[1] <= nextSurfY)
			{
				float dy = prevPos[1] - pos[1];
				float frac = 1.0;
				if (dy > 0.01)
					frac = Math.Clamp((prevPos[1] - nextSurfY) / dy, 0.0, 1.0);

				impactPos = prevPos + (pos - prevPos) * frac;
				impactPos[1] = nextSurfY;
				tofS = (i + frac) * dt;
				return true;
			}
		}

		return false;
	}

	//------------------------------------------------------------------------------------------------
	bool ComputeCcrpCue(vector targetPos, out float ttrS, out float slantRangeM)
	{
		ttrS = 0.0;
		slantRangeM = 0.0;

		if (!m_Flight || !m_Flight.GetOwner())
			return false;

		IEntity owner = m_Flight.GetOwner();
		vector origin = owner.GetOrigin();
		slantRangeM = vector.Distance(origin, targetPos);

		vector vel = m_Flight.GetVelocity();
		float dx = targetPos[0] - origin[0];
		float dz = targetPos[2] - origin[2];
		float horizDist = Math.Sqrt(dx * dx + dz * dz);
		float closingGs = (vel[0] * dx + vel[2] * dz) / Math.Max(horizDist, 1.0);
		if (closingGs < 15.0)
			return false;

		float slTempC = 15.0;
		float slPressPa = 101325.0;
		if (m_FM)
			m_FM.ResolveEnvironment(owner.GetWorld(), slTempC, slPressPa);

		float sigma = F35R_Atmosphere.GetDensityRatio(origin[1], slTempC, slPressPa);
		float hDrop = Math.Max(origin[1] - targetPos[1], 10.0);
		float fallTime = Math.Sqrt(Math.Max(2.0 * hDrop / 9.81, 0.1)) * (1.0 + 0.03 * sigma);
		float dropRange = closingGs * fallTime;

		ttrS = (horizDist - dropRange) / closingGs;
		return true;
	}

	//------------------------------------------------------------------------------------------------
	// Public Getters
	//------------------------------------------------------------------------------------------------
	bool HasLaserSpot() { return m_bHasLaserSpot; }
	vector GetLaserSpotPos() { return m_vLaserSpotPos; }
	float GetLaserSpotRangeM() { return m_fLaserRangeM; }
	vector GetAimPoint() { return m_vAimPoint; }
	float GetAimRangeM() { return m_fAimRangeM; }

	string GetLaserCodeString()
	{
		if (!m_Sys)
			return "1688";

		return string.Format("%1", m_Sys.GetLaserCode());
	}
}
