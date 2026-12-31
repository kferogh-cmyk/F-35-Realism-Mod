//------------------------------------------------------------------------------------------------
[ComponentEditorProps(category: "F35R/Warnings", description: "APL-SA compliant FWS_AudioRouter subclass routing GPWS/Stall/Fire/Warning events to F-35B Betty voice callouts in COC_F35_Jet.acp.")]
class F35R_FwsAudioRouterClass : FWS_AudioRouterClass
{
}

//------------------------------------------------------------------------------------------------
//! Routes Flight Warning Systems (FWS) alert events through Driftusy's native F-35B Betty
//! voice events defined in `COC_F35_Jet.acp` while keeping all FWS cooldowns, same-event guards,
//! volume handling, and remaining radio-altimeter / TCAS callouts intact.
//------------------------------------------------------------------------------------------------
class F35R_FwsAudioRouter : FWS_AudioRouter
{
	[Attribute("1", UIWidgets.CheckBox, "Route FWS warnings through F-35B Betty voice events in COC_F35_Jet.acp.", category: "F35R Betty")]
	protected bool m_bUseF35Betty;

	//------------------------------------------------------------------------------------------------
	override bool PlayIgnoringAudience(string soundEvent)
	{
		if (m_bUseF35Betty)
			soundEvent = MapToF35Betty(soundEvent);

		return super.PlayIgnoringAudience(soundEvent);
	}

	//------------------------------------------------------------------------------------------------
	protected string MapToF35Betty(string soundEvent)
	{
		if (soundEvent == "SOUND_GPWS_Pullup"
			|| soundEvent == "SOUND_GPWS_TerrainTerrain"
			|| soundEvent == "SOUND_GPWS_TooLowTerrain"
			|| soundEvent == "SOUND_GPWS_CautionTerrain")
		{
			return "SOUND_COC_F35_VO_PULLUP";
		}

		if (soundEvent == "SOUND_GPWS_Sinkrate"
			|| soundEvent == "SOUND_GPWS_DontSink"
			|| soundEvent == "SOUND_GPWS_Glideslope")
		{
			return "SOUND_COC_F35_VO_ALTITUDE";
		}

		if (soundEvent == "SOUND_GPWS_TooLowGear"
			|| soundEvent == "SOUND_GPWS_GearUp")
		{
			return "SOUND_COC_F35_VO_GEAR";
		}

		if (soundEvent == "SOUND_GPWS_Stall")
			return "SOUND_COC_F35_VO_STALL";

		if (soundEvent == "SOUND_GPWS_FireBell")
			return "SOUND_COC_F35_VO_ENGINEFIRE";

		if (soundEvent == "SOUND_GPWS_BankAngle"
			|| soundEvent == "SOUND_GPWS_Overspeed")
		{
			return "SOUND_COC_F35_VO_WARNING";
		}

		return soundEvent;
	}
}
