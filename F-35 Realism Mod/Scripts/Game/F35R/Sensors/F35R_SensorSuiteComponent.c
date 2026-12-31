//------------------------------------------------------------------------------------------------
[ComponentEditorProps(category: "F35R/Sensors", description: "Opt-in RDF AN/APG-81 AESA radar, AN/ASQ-239 Barracuda RWR/ESM, and 3D aspect-dependent low-observable F-35B stealth RCS.")]
class F35R_SensorSuiteComponentClass : ScriptComponentClass
{
}

//------------------------------------------------------------------------------------------------
//! Integrates Radar Development Framework (RDF) with the F-35B DCS avionics & electrical bus.
//! Models a realistic 3D viewing-angle-dependent stealth RCS polar (azimuth, elevation, bank,
//! bowtie diffraction lobes, weapons-bay ventral spike, STOVL doors, external stores, and
//! radar wavelength counter-stealth resonance).
//!
//! Runs at 4 Hz (`0.25 s` accumulator) with zero static ref tables and clean unregister on delete.
//------------------------------------------------------------------------------------------------
class F35R_SensorSuiteComponent : ScriptComponent
{
	//------------------------------------------------------------------------------------------------
	// 3D Aspect Stealth RCS Parameters (X-band baseline, m^2)
	//------------------------------------------------------------------------------------------------
	[Attribute("0.002", UIWidgets.EditBox, "Clean nose-on frontal RCS (0 deg az), m^2 (-27 dBsm).", category: "F35R Stealth")]
	protected float m_fRcsNoseM2;

	[Attribute("0.12", UIWidgets.EditBox, "Clean broadside beam RCS (90 deg az), m^2.", category: "F35R Stealth")]
	protected float m_fRcsBeamM2;

	[Attribute("0.28", UIWidgets.EditBox, "Clean tail-on exhaust RCS (180 deg az), m^2.", category: "F35R Stealth")]
	protected float m_fRcsTailM2;

	[Attribute("0.20", UIWidgets.EditBox, "Dorsal top-down RCS (+90 deg el), m^2.", category: "F35R Stealth")]
	protected float m_fRcsDorsalM2;

	[Attribute("0.24", UIWidgets.EditBox, "Ventral bottom-up RCS (-90 deg el), m^2.", category: "F35R Stealth")]
	protected float m_fRcsVentralM2;

	[Attribute("0.045", UIWidgets.EditBox, "Aligned planform edge-diffraction spike at +-38 / +-142 deg, m^2.", category: "F35R Stealth")]
	protected float m_fRcsEdgeSpikeM2;

	[Attribute("0.45", UIWidgets.EditBox, "RCS spike added when internal weapons bays are open, m^2.", category: "F35R Stealth")]
	protected float m_fBaysOpenRcsM2;

	[Attribute("0.40", UIWidgets.EditBox, "RCS spike when STOVL lift-fan / 3BSM doors are open, m^2.", category: "F35R Stealth")]
	protected float m_fStovlDoorsRcsM2;

	[Attribute("180.0", UIWidgets.EditBox, "RCS increase per unit external pylon CD0.", category: "F35R Stealth")]
	protected float m_fExtStoresRcsPerCd0;

	[Attribute("0.25", UIWidgets.Slider, "Sensor/RWR tick interval, s (4 Hz default).", "0.1 1.0 0.05", category: "F35R Sensors")]
	protected float m_fScanIntervalS;

	protected static int s_iNextRadarId = 35001;

	protected COC_F35_FlightComponent m_Flight;
	protected F35R_ElectricalBusComponent m_Bus;
	protected F35R_SystemsManagerComponent m_Sys;
	protected F35R_FlightModelComponent m_FM;
	protected COC_F35_WeaponsComponent m_Weapons;
	protected RDF_RadarNetworkAPI m_NetApi;
	protected RDF_RadarDatalinkAPI m_DatalinkApi;
	protected RplComponent m_Rpl;
	protected int m_iSourceRadarId;

	protected ref RDF_RadarSensor m_Sensor;
	protected ref array<ref RDF_RadarRwrThreat> m_aRwrThreats = {};
	protected ref array<ref RDF_RadarDatalinkTrack> m_aMadlTracks = {};
	protected ref array<ref RDF_RadarFusedTrack> m_aFusedTracks = {};
	protected int m_iMaxRwrLevel;
	protected float m_fCurrentRcsM2 = 0.002;
	protected float m_fScanAccum;
	protected bool m_bRadarWasActive;
	protected vector m_vMadlQueryPos;
	protected IEntity m_MadlBestCand;
	protected float m_fMadlBestDistSq;

	//------------------------------------------------------------------------------------------------
	protected static float SmoothStep01(float a, float b, float x)
	{
		float d = b - a;
		if (Math.AbsFloat(d) < 0.00001)
			return 0.0;

		float t = Math.Clamp((x - a) / d, 0.0, 1.0);
		return t * t * (3.0 - 2.0 * t);
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		m_Flight = COC_F35_FlightComponent.Cast(owner.FindComponent(COC_F35_FlightComponent));
		m_Bus = F35R_ElectricalBusComponent.Cast(owner.FindComponent(F35R_ElectricalBusComponent));
		m_Sys = F35R_SystemsManagerComponent.Cast(owner.FindComponent(F35R_SystemsManagerComponent));
		m_FM = F35R_FlightModelComponent.Cast(owner.FindComponent(F35R_FlightModelComponent));
		m_Weapons = COC_F35_WeaponsComponent.Cast(owner.FindComponent(COC_F35_WeaponsComponent));
		m_NetApi = RDF_RadarNetworkAPI.Cast(owner.FindComponent(RDF_RadarNetworkAPI));
		m_DatalinkApi = RDF_RadarDatalinkAPI.Cast(owner.FindComponent(RDF_RadarDatalinkAPI));
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));

		m_iSourceRadarId = s_iNextRadarId;
		s_iNextRadarId++;

		m_Sensor = new RDF_RadarSensor();
		m_Sensor.ConfigureMode(ERDF_RadarSensorMode.RDF_RADAR_MODE_SEARCH, 64);
		m_Sensor.ApplyGameplayFidelity(ERDF_RadarFidelityPreset.RDF_FIDELITY_AIRBORNE);
		m_Sensor.SetEnabled(false);

		if (m_NetApi)
		{
			m_NetApi.SetEnabled(false);
			m_NetApi.SetEmitting(false);
		}

		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (owner)
			RDF_RadarScattererRegistry.Unregister(owner);

		RDF_RadarDatalinkHub hub = RDF_RadarDatalinkHub.Get();
		if (hub && m_iSourceRadarId != 0)
			hub.RemoveSource(m_iSourceRadarId);

		m_Sensor = null;
		m_aRwrThreats.Clear();
		m_aMadlTracks.Clear();
		m_aFusedTracks.Clear();
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		m_fScanAccum += Math.Min(timeSlice, 0.25);
		if (m_fScanAccum < m_fScanIntervalS)
			return;

		m_fScanAccum = 0.0;
		UpdateSensors(owner);
	}

	//------------------------------------------------------------------------------------------------
	//! Computes the exact 3D aspect-dependent RCS (m^2) seen by a radar at `radarWorldPos`
	//! operating at `wavelengthM` (accounts for azimuth, elevation, bank, bowtie diffraction
	//! spikes, weapons-bay ventral cavity, STOVL doors, external stores, and counter-stealth bands).
	float ComputeAspectRcsM2(vector radarWorldPos, float wavelengthM)
	{
		IEntity owner = GetOwner();
		if (!owner)
			return Math.Max(m_fRcsNoseM2, 0.001);

		vector toRadar = radarWorldPos - owner.GetOrigin();
		float dist = toRadar.Length();
		vector localDir = Vector(0, 0, 1);
		if (dist > 0.01)
			localDir = owner.VectorToLocal(toRadar * (1.0 / dist));

		// Body-frame viewing angles: az 0 = nose, 90 = beam, 180 = tail; el +90 = top, -90 = belly
		float azDeg = Math.Atan2(Math.AbsFloat(localDir[0]), localDir[2]) * Math.RAD2DEG;
		float elRad = Math.Asin(Math.Clamp(localDir[1], -1.0, 1.0));
		float elDeg = elRad * Math.RAD2DEG;
		float cosEl = Math.Cos(elRad);
		float sinEl2 = Math.Sin(elRad) * Math.Sin(elRad);

		// Horizontal azimuth stealth polar
		float azRcs;
		if (azDeg <= 90.0)
		{
			// Ultra-low nose cone (0..30 deg), then smooth rise to broadside beam (90 deg)
			float tFront = SmoothStep01(22.0, 90.0, azDeg);
			azRcs = m_fRcsNoseM2 + (m_fRcsBeamM2 - m_fRcsNoseM2) * tFront;
		}
		else
		{
			// Smooth rise from beam (90 deg) to rear exhaust cavity (180 deg)
			float tRear = SmoothStep01(90.0, 180.0, azDeg);
			azRcs = m_fRcsBeamM2 + (m_fRcsTailM2 - m_fRcsBeamM2) * tRear;
		}

		// Aligned planform edge-diffraction bowtie spikes at +-38 deg and +-142 deg
		float dFront = (azDeg - 38.0) / 6.0;
		float dRear = (azDeg - 142.0) / 6.0;
		float spike = Math.Pow(2.718281828459045, -dFront * dFront) + Math.Pow(2.718281828459045, -dRear * dRear);
		azRcs += m_fRcsEdgeSpikeM2 * spike * cosEl;

		// Blend dorsal (+90) or ventral (-90) planform RCS based on elevation/bank angle
		float elTarget = m_fRcsDorsalM2;
		if (elDeg < 0.0)
			elTarget = m_fRcsVentralM2;

		float rcs = azRcs * (1.0 - sinEl2) + elTarget * sinEl2;

		// Configuration RCS penalties
		bool baysOpen = m_Flight && m_Flight.HasFlag(COC_F35_FlightComponent.F_BAYS);
		if (baysOpen)
		{
			float ventralExpose = 1.0 + 1.8 * Math.Max(0.0, -localDir[1]);
			rcs += m_fBaysOpenRcsM2 * ventralExpose;
		}

		if (m_Flight && m_Flight.m_fStovlBlend > 0.05)
			rcs += m_fStovlDoorsRcsM2 * m_Flight.m_fStovlBlend;

		// Exact per-store & drop-tank external RCS (0.0 m^2 for internal bay carriage!)
		float extRcsM2 = 0.0;
		if (m_Weapons)
		{
			float wmUnused = 0.0;
			float wdUnused = 0.0;
			m_Weapons.F35R_GetStoresMassDragAndRcs(wmUnused, wdUnused, extRcsM2);
		}
		else if (m_FM)
		{
			extRcsM2 = Math.Max(m_FM.GetExternalDragCD0(), 0.0) * m_fExtStoresRcsPerCd0;
		}

		if (extRcsM2 > 0.0)
		{
			// External stores/tanks are slightly smaller nose-on than broadside, but still break stealth
			float storeAspect = 0.65 + 0.35 * Math.Sin(azDeg * Math.DEG2RAD);
			rcs += extRcsM2 * storeAspect;
		}

		// Counter-stealth wavelength resonance scaling (RAM loses efficiency at long wavelengths)
		float waveScale = 1.0;
		if (wavelengthM > 0.05)
		{
			if (wavelengthM <= 0.15)
				waveScale = 1.0 + 0.6 * SmoothStep01(0.05, 0.15, wavelengthM);
			else if (wavelengthM <= 1.0)
				waveScale = 1.6 + 4.9 * SmoothStep01(0.15, 1.0, wavelengthM);
			else
				waveScale = 7.5;
		}

		return Math.Max(rcs * waveScale, 0.001);
	}

	//------------------------------------------------------------------------------------------------
	//! Called by `RDF_RadarScanner.Scan` immediately before an external radar evaluates this jet,
	//! so every radar sees our exact viewing-angle & wavelength-dependent RCS.
	void ApplyAspectRcsForRadar(vector radarWorldPos, float wavelengthM)
	{
		IEntity owner = GetOwner();
		if (!owner)
			return;

		RDF_RadarScatterer sc = RDF_RadarScattererRegistry.Find(owner);
		if (!sc)
			return;

		float rcs = ComputeAspectRcsM2(radarWorldPos, wavelengthM);
		sc.m_MeanRcsM2 = rcs;
		sc.m_RcsM2 = rcs;
		// Zero box extents so RDF_RadarRcsModel.AspectRcsFromObb passes our exact polar RCS straight through
		sc.m_SizeX = 0.0;
		sc.m_SizeY = 0.0;
		sc.m_SizeZ = 0.0;
	}

	//------------------------------------------------------------------------------------------------
	protected void UpdateSensors(IEntity owner)
	{
		if (!owner)
			return;

		bool destroyed = m_Flight && m_Flight.IsDestroyed();
		bool avionicsOn = !destroyed && m_Bus && m_Bus.IsAvionicsPowered();
		bool mainGenOn = !destroyed && m_Bus && m_Bus.IsMainGenOnline();
		bool radarSwitch = m_Sys && m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_RADAR_OPR);
		bool rwrSwitch = m_Sys && m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_RWR_OPR);
		bool radarActive = mainGenOn && radarSwitch;

		// --- AN/ASQ-239 Barracuda RWR ---
		m_aRwrThreats.Clear();
		m_iMaxRwrLevel = 0;
		if (avionicsOn && rwrSwitch)
		{
			RDF_RadarRwr.CollectForVictim(owner, m_aRwrThreats);
			m_iMaxRwrLevel = RDF_RadarRwr.GetHighestLevelInt(owner);
		}

		// Compute pilot TSD RCS readout: peak RCS exposed to illuminating threats, else clean nose-on
		float displayRcs = ComputeAspectRcsM2(owner.GetOrigin() + owner.VectorToParent(vector.Forward) * 1000.0, 0.032);
		if (!m_aRwrThreats.IsEmpty())
		{
			float worst = 0.0;
			int bestLvl = 0;
			foreach (RDF_RadarRwrThreat th : m_aRwrThreats)
			{
				if (!th || !th.m_Source)
					continue;
				float thRcs = ComputeAspectRcsM2(th.m_Source.GetOrigin(), 0.032);
				if (th.m_Level > bestLvl || (th.m_Level == bestLvl && thRcs > worst))
				{
					bestLvl = th.m_Level;
					worst = thRcs;
				}
			}
			if (worst > 0.0)
				displayRcs = worst;
		}
		m_fCurrentRcsM2 = Math.Max(displayRcs, 0.001);

		// Register aircraft in RDF scatterer table (zero box extents = exact polar passthrough)
		RDF_RadarScatterer sc = RDF_RadarScattererRegistry.RegisterWithRadio(owner, owner.GetOrigin(), radarActive, 1.0, 9.5e9, 12000.0, 34.0);
		if (sc)
		{
			sc.m_MeanRcsM2 = m_fCurrentRcsM2;
			sc.m_RcsM2 = m_fCurrentRcsM2;
			sc.m_SizeX = 0.0;
			sc.m_SizeY = 0.0;
			sc.m_SizeZ = 0.0;
			sc.m_CharacteristicLengthM = 15.6;
			sc.m_SwerlingModel = 1;
		}

		// --- AN/APG-81 AESA Radar Tick + MADL Datalink Publish/Ingest ---
		if (m_NetApi)
		{
			m_NetApi.SetEnabled(radarActive);
			m_NetApi.SetEmitting(radarActive);
		}

		RDF_RadarDatalinkHub hub = RDF_RadarDatalinkHub.Get();
		if (m_Sensor)
		{
			m_Sensor.SetEnabled(radarActive);
			if (radarActive)
			{
				m_Sensor.Tick(owner, m_NetApi);
				m_bRadarWasActive = true;

				// Publish ownship tracks to MADL datalink hub (and network datalink component if present)
				array<ref RDF_RadarTrack> ownTracks = m_Sensor.GetTracks();
				if (ownTracks && !ownTracks.IsEmpty() && (hub || m_DatalinkApi))
				{
					array<ref RDF_RadarDatalinkTrack> pub = {};
					float worldTimeS = 0.0;
					BaseWorld w = owner.GetWorld();
					if (w)
						worldTimeS = w.GetWorldTime() * 0.001;

					vector ownPos = owner.GetOrigin();
					foreach (RDF_RadarTrack tr : ownTracks)
					{
						if (!tr)
							continue;
						if (!tr.m_Confirmed && tr.m_HitCount < 2)
							continue;

						RDF_RadarDatalinkTrack dl = new RDF_RadarDatalinkTrack();
						dl.m_SourceRadarId = m_iSourceRadarId;
						dl.m_LocalTrackId = tr.m_TrackId;
						dl.m_WorldPos = tr.m_FilteredPosition;
						dl.m_Velocity = tr.m_FilteredVelocity;
						dl.m_RangeM = tr.m_FilteredRangeM;
						dl.m_AzimuthDeg = tr.m_FilteredAzimuthDeg;
						dl.m_ElevationDeg = tr.m_FilteredElevationDeg;
						dl.m_RangeRateMs = tr.m_FilteredRangeRateMs;
						dl.m_SnrDb = tr.m_LastSnrDb;
						dl.m_Type = tr.m_Type;
						dl.m_Iff = ERDF_RadarIff.RDF_IFF_UNKNOWN;
						dl.m_TimeS = worldTimeS;
						dl.m_RadarOrigin = ownPos;
						dl.m_NctrClass = tr.m_NctrClass;
						dl.m_NctrConfidence = tr.m_NctrConfidence;
						dl.m_Confidence = tr.m_Confidence;
						pub.Insert(dl);
					}

					if (!pub.IsEmpty())
					{
						if (hub)
						{
							hub.RemoveSource(m_iSourceRadarId);
							hub.PublishTracks(pub);
						}
						if (m_DatalinkApi)
							m_DatalinkApi.PublishTracks(pub);
					}
				}
			}
			else if (m_bRadarWasActive)
			{
				m_Sensor.ClearTracks();
				if (hub && m_iSourceRadarId != 0)
					hub.RemoveSource(m_iSourceRadarId);
				m_bRadarWasActive = false;
			}
		}

		// Ingest MADL tracks shared by other flight members / AWACS / SAM datalinks
		m_aMadlTracks.Clear();
		m_aFusedTracks.Clear();
		if (avionicsOn && hub)
		{
			array<ref RDF_RadarDatalinkTrack> rawDl = {};
			hub.GetTracksInRadius(owner.GetOrigin(), 80000.0, rawDl);
			foreach (RDF_RadarDatalinkTrack dtItem : rawDl)
			{
				if (!dtItem)
					continue;
				if (dtItem.m_SourceRadarId == m_iSourceRadarId)
					continue;
				m_aMadlTracks.Insert(dtItem);
			}

			array<ref RDF_RadarFusedTrack> fused = hub.GetFusedTracks();
			if (fused)
			{
				foreach (RDF_RadarFusedTrack ft : fused)
				{
					if (ft)
						m_aFusedTracks.Insert(ft);
				}
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected bool QueryMadlEntity(IEntity e)
	{
		if (!e || e.IsDeleted())
			return true;

		IEntity root = e.GetRootParent();
		if (!root || root == GetOwner())
			return true;

		COC_F35_FlightComponent jet = COC_F35_FlightComponent.Cast(root.FindComponent(COC_F35_FlightComponent));
		if (jet && jet.IsDestroyed())
			return true;

		float d2 = vector.DistanceSq(root.GetOrigin(), m_vMadlQueryPos);
		if (d2 < m_fMadlBestDistSq)
		{
			bool isAir = jet != null;
			if (!isAir)
				isAir = root.FindComponent(HelicopterControllerComponent) != null;
			if (!isAir)
				isAir = root.FindComponent(AirplaneControllerComponent) != null;
			if (isAir)
			{
				m_fMadlBestDistSq = d2;
				m_MadlBestCand = root;
			}
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! Bridges ownship AN/APG-81 RDF tracks and incoming MADL shared tracks to the weapon seeker.
	IEntity FindBestRdfAirTarget(vector origin, vector dir, float maxRangeM, float maxConeDeg, out vector targetPos, out bool fromMadl)
	{
		targetPos = vector.Zero;
		fromMadl = false;

		IEntity owner = GetOwner();
		if (!owner)
			return null;

		BaseWorld world = owner.GetWorld();
		if (!world)
			return null;

		float cosLim = Math.Cos(maxConeDeg * Math.DEG2RAD);
		float bestDot = cosLim;
		IEntity bestEnt = null;
		int bestScattererId = -1;

		// 1. Ownship AN/APG-81 radar tracks
		if (m_Sensor && m_bRadarWasActive)
		{
			array<ref RDF_RadarTrack> tracks = m_Sensor.GetTracks();
			if (tracks)
			{
				foreach (RDF_RadarTrack tr : tracks)
				{
					if (!tr)
						continue;

					IEntity cand = tr.m_Entity;
					if (!cand)
						cand = m_Sensor.GetDebugTruthEntity(tr.m_ScattererId);
					if (!cand || cand.IsDeleted() || cand == owner)
						continue;

					vector cp = cand.GetOrigin();
					if (cp[1] <= world.GetSurfaceY(cp[0], cp[2]) + 10.0)
						continue;

					vector to = cp - origin;
					float dist = to.Length();
					if (dist < 150.0 || dist > maxRangeM)
						continue;

					float d = vector.Dot(to * (1.0 / dist), dir);
					if (d > bestDot)
					{
						bestDot = d;
						bestEnt = cand;
						targetPos = cp;
						fromMadl = false;
						bestScattererId = tr.m_ScattererId;
					}
				}
			}
		}

		// 2. Incoming MADL shared tracks (resolve nearby dynamic aircraft entity)
		foreach (RDF_RadarDatalinkTrack dl : m_aMadlTracks)
		{
			if (!dl)
				continue;

			vector tp = dl.m_WorldPos;
			if (tp[1] <= world.GetSurfaceY(tp[0], tp[2]) + 12.0)
				continue;

			vector toDl = tp - origin;
			float distDl = toDl.Length();
			if (distDl < 150.0 || distDl > maxRangeM)
				continue;

			float dDl = vector.Dot(toDl * (1.0 / distDl), dir);
			if (dDl <= bestDot)
				continue;

			m_vMadlQueryPos = tp;
			m_MadlBestCand = null;
			m_fMadlBestDistSq = 80.0 * 80.0;
			world.QueryEntitiesBySphere(tp, 80.0, QueryMadlEntity, null, EQueryEntitiesFlags.DYNAMIC);
			if (m_MadlBestCand)
			{
				bestDot = dDl;
				bestEnt = m_MadlBestCand;
				targetPos = m_MadlBestCand.GetOrigin();
				fromMadl = true;
				bestScattererId = -1;
			}
		}

		if (m_Sensor && bestEnt && !fromMadl && bestScattererId >= 0)
			m_Sensor.DesignateScattererId(bestScattererId);

		return bestEnt;
	}

	//------------------------------------------------------------------------------------------------
	// Public Sensor & Threat Getters
	//------------------------------------------------------------------------------------------------
	array<ref RDF_RadarTarget> GetPlots()
	{
		if (!m_Sensor)
			return null;
		return m_Sensor.GetPlots();
	}

	array<ref RDF_RadarTrack> GetTracks()
	{
		if (!m_Sensor)
			return null;
		return m_Sensor.GetTracks();
	}

	array<ref RDF_RadarRwrThreat> GetRwrThreats() { return m_aRwrThreats; }
	array<ref RDF_RadarDatalinkTrack> GetMadlTracks() { return m_aMadlTracks; }
	array<ref RDF_RadarFusedTrack> GetFusedTracks() { return m_aFusedTracks; }
	int GetMadlTrackCount() { return m_aMadlTracks.Count(); }
	bool IsMadlActive() { return m_Bus && m_Bus.IsAvionicsPowered() && RDF_RadarDatalinkHub.Get() != null; }
	int GetMaxRwrLevel() { return m_iMaxRwrLevel; }
	float GetCurrentRcsM2() { return m_fCurrentRcsM2; }
	bool IsRadarActive() { return m_bRadarWasActive; }

	bool IsRwrActive()
	{
		return m_Bus && m_Bus.IsAvionicsPowered() && m_Sys && m_Sys.HasSysFlag(F35R_SystemsManagerComponent.SYS_RWR_OPR);
	}

	int GetTrackCount()
	{
		if (!m_Sensor)
			return 0;
		return m_Sensor.CountConfirmedTracks();
	}

	int GetPlotCount()
	{
		if (!m_Sensor)
			return 0;
		return m_Sensor.CountDetectedPlots();
	}
}
