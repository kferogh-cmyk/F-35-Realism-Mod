//! Clean-room F-35B EFM Layer 5: Visual animation, HUD signal, and camera-shake bridge.
//! Runs exclusively in EOnFrame (never performs physics or force application).
//! Pre-caches all SignalsManagerComponent signal indices once during EOnInit.

[ComponentEditorProps(category: "GameScripted/F35_EFM", description: "Bridges F35EFM telemetry to animation signals, vapor, wing flex, and cockpit shake")]
class F35EFM_AnimationBridgeComponentClass : ScriptComponentClass
{
}

class F35EFM_AnimationBridgeComponent : ScriptComponent
{
	protected F35EFM_ControllerComponent m_Controller;
	protected SignalsManagerComponent m_Signals;

	// Pre-cached signal IDs
	protected int m_iSigTailL;
	protected int m_iSigTailR;
	protected int m_iSigFlapL;
	protected int m_iSigFlapR;
	protected int m_iSigLEF;
	protected int m_iSigRudL;
	protected int m_iSigRudR;
	protected int m_iSigSpeedbrake;
	protected int m_iSigNozzleDeg;
	protected int m_iSigLiftFanDoor;
	protected int m_iSigGearAnim;
	protected int m_iSigGearCompNose;
	protected int m_iSigGearCompLeft;
	protected int m_iSigGearCompRight;
	protected int m_iSigNoseSteer;
	protected int m_iSigN1;
	protected int m_iSigN2;
	protected int m_iSigAB;
	protected int m_iSigBuffet;
	protected int m_iSigWingFlex;
	protected int m_iSigVapor;
	protected int m_iSigAoA;
	protected int m_iSigNz;
	protected int m_iSigMach;
	protected int m_iSigCAS;

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		SetEventMask(owner, EntityEvent.INIT | EntityEvent.FRAME);
	}

	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);
		m_Controller = F35EFM_ControllerComponent.Cast(owner.FindComponent(F35EFM_ControllerComponent));
		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));

		if (!m_Signals)
			return;

		m_iSigTailL = m_Signals.AddOrFindSignal("efm_tail_l_deg");
		m_iSigTailR = m_Signals.AddOrFindSignal("efm_tail_r_deg");
		m_iSigFlapL = m_Signals.AddOrFindSignal("efm_flap_l_deg");
		m_iSigFlapR = m_Signals.AddOrFindSignal("efm_flap_r_deg");
		m_iSigLEF = m_Signals.AddOrFindSignal("efm_lef_deg");
		m_iSigRudL = m_Signals.AddOrFindSignal("efm_rud_l_deg");
		m_iSigRudR = m_Signals.AddOrFindSignal("efm_rud_r_deg");
		m_iSigSpeedbrake = m_Signals.AddOrFindSignal("efm_speedbrake");
		m_iSigNozzleDeg = m_Signals.AddOrFindSignal("efm_nozzle_deg");
		m_iSigLiftFanDoor = m_Signals.AddOrFindSignal("efm_liftfan_door");
		m_iSigGearAnim = m_Signals.AddOrFindSignal("efm_gear_anim");
		m_iSigGearCompNose = m_Signals.AddOrFindSignal("efm_gear_comp_nose");
		m_iSigGearCompLeft = m_Signals.AddOrFindSignal("efm_gear_comp_left");
		m_iSigGearCompRight = m_Signals.AddOrFindSignal("efm_gear_comp_right");
		m_iSigNoseSteer = m_Signals.AddOrFindSignal("efm_nose_steer_deg");
		m_iSigN1 = m_Signals.AddOrFindSignal("efm_n1_pct");
		m_iSigN2 = m_Signals.AddOrFindSignal("efm_n2_pct");
		m_iSigAB = m_Signals.AddOrFindSignal("efm_afterburner");
		m_iSigBuffet = m_Signals.AddOrFindSignal("efm_buffet");
		m_iSigWingFlex = m_Signals.AddOrFindSignal("efm_wing_flex");
		m_iSigVapor = m_Signals.AddOrFindSignal("efm_vapor");
		m_iSigAoA = m_Signals.AddOrFindSignal("efm_aoa_deg");
		m_iSigNz = m_Signals.AddOrFindSignal("efm_nz");
		m_iSigMach = m_Signals.AddOrFindSignal("efm_mach");
		m_iSigCAS = m_Signals.AddOrFindSignal("efm_cas_kt");
	}

	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (!m_Controller || !m_Signals)
			return;

		F35EFM_TelemetryState t = m_Controller.GetTelemetry();
		if (!t)
			return;

		m_Signals.SetSignalValue(m_iSigTailL, t.m_fTaileronLDeg);
		m_Signals.SetSignalValue(m_iSigTailR, t.m_fTaileronRDeg);
		m_Signals.SetSignalValue(m_iSigFlapL, t.m_fFlaperonLDeg);
		m_Signals.SetSignalValue(m_iSigFlapR, t.m_fFlaperonRDeg);
		m_Signals.SetSignalValue(m_iSigLEF, t.m_fLEFDeg);
		m_Signals.SetSignalValue(m_iSigRudL, t.m_fRudderLDeg);
		m_Signals.SetSignalValue(m_iSigRudR, t.m_fRudderRDeg);
		m_Signals.SetSignalValue(m_iSigSpeedbrake, t.m_fSpeedbrake01);
		m_Signals.SetSignalValue(m_iSigNozzleDeg, t.m_fNozzleDeg);
		m_Signals.SetSignalValue(m_iSigLiftFanDoor, t.m_fLiftFanDoor01);
		m_Signals.SetSignalValue(m_iSigGearAnim, t.m_fGearAnim01);
		m_Signals.SetSignalValue(m_iSigGearCompNose, t.m_fGearCompNoseM);
		m_Signals.SetSignalValue(m_iSigGearCompLeft, t.m_fGearCompLeftM);
		m_Signals.SetSignalValue(m_iSigGearCompRight, t.m_fGearCompRightM);
		m_Signals.SetSignalValue(m_iSigNoseSteer, t.m_fNoseSteerDeg);
		m_Signals.SetSignalValue(m_iSigN1, t.m_fN1Pct);
		m_Signals.SetSignalValue(m_iSigN2, t.m_fN2Pct);
		if (t.m_bAfterburner)
			m_Signals.SetSignalValue(m_iSigAB, 1.0);
		else
			m_Signals.SetSignalValue(m_iSigAB, 0.0);
		m_Signals.SetSignalValue(m_iSigBuffet, t.m_fBuffet01);
		m_Signals.SetSignalValue(m_iSigWingFlex, t.m_fWingFlex01);
		m_Signals.SetSignalValue(m_iSigVapor, t.m_fVapor01);
		m_Signals.SetSignalValue(m_iSigAoA, t.m_fAlphaDeg);
		m_Signals.SetSignalValue(m_iSigNz, t.m_fNz);
		m_Signals.SetSignalValue(m_iSigMach, t.m_fMach);
		m_Signals.SetSignalValue(m_iSigCAS, t.m_fCASMs * F35EFM_Math.MS_TO_KT);
	}
}
