//------------------------------------------------------------------------------------------------
//! Hooks every RDF radar scan so external radars evaluate the DCS F-35B's exact 3D viewing-angle
//! (azimuth, elevation, bank, configuration) and wavelength-dependent stealth RCS.
//------------------------------------------------------------------------------------------------
modded class RDF_RadarScanner
{
	override void Scan(IEntity subject, array<ref RDF_RadarTarget> outTargets)
	{
		if (subject && COC_F35_FlightComponent.s_aJets && !COC_F35_FlightComponent.s_aJets.IsEmpty())
		{
			vector radarPos = subject.GetOrigin();
			float wavelengthM = 0.032; // X-band default (9.4 GHz)

			if (m_Settings && m_Settings.m_Hardware)
			{
				BaseWorld world = subject.GetWorld();
				float worldTimeS = 0.0;
				if (world)
					worldTimeS = world.GetWorldTime() * 0.001;

				int scanNum = m_Settings.m_Hardware.GetScanNumber(worldTimeS);
				float freqHz = m_Settings.m_Hardware.GetScanFrequencyHz(scanNum);
				float wl = m_Settings.m_Hardware.GetWavelengthAtFrequencyM(freqHz);
				if (wl > 0.0001)
					wavelengthM = wl;
			}

			foreach (GenericComponent gc : COC_F35_FlightComponent.s_aJets)
			{
				COC_F35_FlightComponent jet = COC_F35_FlightComponent.Cast(gc);
				if (!jet)
					continue;

				IEntity jetOwner = jet.GetOwner();
				if (!jetOwner || jetOwner == subject)
					continue;

				F35R_SensorSuiteComponent sens = jet.F35R_GetSensors();
				if (sens)
					sens.ApplyAspectRcsForRadar(radarPos, wavelengthM);
			}
		}

		super.Scan(subject, outTargets);
	}
}
