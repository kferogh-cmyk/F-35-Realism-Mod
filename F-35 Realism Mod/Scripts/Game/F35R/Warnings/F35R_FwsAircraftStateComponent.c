//------------------------------------------------------------------------------------------------
[ComponentEditorProps(category: "F35R/Warnings", description: "APL-SA compliant F-35B DCS bridge into Flight Warning Systems (GPWS, TCAS, Stall, System Tones).")]
class F35R_FwsAircraftStateComponentClass : FWS_AircraftStateClass
{
}

//------------------------------------------------------------------------------------------------
//! Derives directly from FWS_AircraftState without copying any FWS source code (APL-SA compliant).
//! Suppresses gear/flaps false alarms while the aircraft is cold & dark.
//------------------------------------------------------------------------------------------------
class F35R_FwsAircraftStateComponent : FWS_AircraftState
{
	protected COC_F35_FlightComponent m_Flight;
	protected F35R_ElectricalBusComponent m_Bus;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		m_Flight = COC_F35_FlightComponent.Cast(owner.FindComponent(COC_F35_FlightComponent));
		m_Bus = F35R_ElectricalBusComponent.Cast(owner.FindComponent(F35R_ElectricalBusComponent));
	}

	//------------------------------------------------------------------------------------------------
	override bool IsGearDown()
	{
		if (!m_Flight)
			return true;

		if (m_Bus && !m_Bus.IsAvionicsPowered())
			return true;

		return m_Flight.m_fGearAnim < 0.15;
	}

	//------------------------------------------------------------------------------------------------
	override bool IsFlapsSet()
	{
		if (!m_Flight)
			return true;

		if (m_Bus && !m_Bus.IsAvionicsPowered())
			return true;

		// F-35B auto-schedules LEF/flaperons when gear is down or converting to STOVL
		return m_Flight.m_fGearAnim < 0.5 || m_Flight.m_fStovlBlend > 0.2;
	}

	//------------------------------------------------------------------------------------------------
	override bool IsAutopilotEngaged()
	{
		return m_Flight && m_Flight.HasFlag(COC_F35_FlightComponent.F_AUTOPILOT);
	}

	//------------------------------------------------------------------------------------------------
	override bool IsEngineOn()
	{
		return m_Flight && m_Flight.HasFlag(COC_F35_FlightComponent.F_ENGINE);
	}

	//------------------------------------------------------------------------------------------------
	override bool IsEngineReported()
	{
		return m_Flight != null;
	}

	//------------------------------------------------------------------------------------------------
	override float GetThrottle01()
	{
		if (!m_Flight)
			return 0.0;

		return Math.Clamp(m_Flight.m_fRpm, 0.0, 1.0);
	}

	//------------------------------------------------------------------------------------------------
	override bool IsThrottleReported()
	{
		return m_Flight != null;
	}

	//------------------------------------------------------------------------------------------------
	override bool IsAirframeBurning()
	{
		return m_Flight && m_Flight.IsDestroyed();
	}
}
