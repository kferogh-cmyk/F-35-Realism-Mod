//------------------------------------------------------------------------------------------------
[ComponentEditorProps(category: "F35R/Warnings", description: "APL-SA compliant F-35B DCS bridge into Flight Warning Systems bound directly to F35_EFM.")]
class F35R_FwsAircraftStateComponentClass : FWS_AircraftStateClass
{
}

class F35R_FwsAircraftStateComponent : FWS_AircraftState
{
	protected F35EFM_ControllerComponent m_Efm;
	protected F35R_ElectricalBusComponent m_Bus;

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		m_Efm = F35EFM_ControllerComponent.Cast(owner.FindComponent(F35EFM_ControllerComponent));
		m_Bus = F35R_ElectricalBusComponent.Cast(owner.FindComponent(F35R_ElectricalBusComponent));
	}

	override bool IsGearDown()
	{
		if (!m_Efm || (m_Bus && !m_Bus.IsAvionicsPowered()))
			return true;
		F35EFM_TelemetryState tel = m_Efm.GetTelemetry();
		return !tel || tel.m_fGearAnim01 > 0.85;
	}

	override bool IsFlapsSet()
	{
		if (!m_Efm || (m_Bus && !m_Bus.IsAvionicsPowered()))
			return true;
		F35EFM_TelemetryState tel = m_Efm.GetTelemetry();
		return !tel || tel.m_fGearAnim01 > 0.5 || tel.m_fStovlBlend01 > 0.2;
	}

	override bool IsAutopilotEngaged()
	{
		return false;
	}

	override bool IsEngineOn()
	{
		if (!m_Efm)
			return false;
		F35EFM_TelemetryState tel = m_Efm.GetTelemetry();
		return tel && tel.m_bEngineRunning;
	}

	override bool IsEngineReported()
	{
		return m_Efm != null;
	}

	override float GetThrottle01()
	{
		if (!m_Efm)
			return 0.0;
		return m_Efm.GetThrottleInput();
	}

	override bool IsThrottleReported()
	{
		return m_Efm != null;
	}

	override bool IsAirframeBurning()
	{
		return false;
	}
}
