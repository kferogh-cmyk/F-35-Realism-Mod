//------------------------------------------------------------------------------------------------
//! Hooks released GBU-12 / GBU-32 bombs on DCS F-35B jets into SOFLAM Integration Core
//! 4-digit buddy-lasing codes. Vanilla Driftusy jets are completely unaffected.
//------------------------------------------------------------------------------------------------
modded class COC_F35_GuidedStore
{
	override protected void FlyBomb(float dt, float speed, vector g)
	{
		if (m_Shooter && m_fAge >= 0.45)
		{
			F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(m_Shooter.FindComponent(F35R_SystemsManagerComponent));
			if (sys)
			{
				GTG_SOFLAM_LaserTargetManager mgr = GTG_SOFLAM_LaserTargetManager.GetInstance();
				if (mgr)
				{
					string codeStr = string.Format("%1", sys.GetLaserCode());
					vector myPos = GetOrigin();
					GTG_SOFLAM_LaserTarget tgt = mgr.GetClosestTargetByCode(codeStr, myPos);
					if (tgt)
					{
						vector spotPos = tgt.GetPosition();
						float dist = vector.Distance(myPos, spotPos);
						if (dist <= 12000.0 && dist > 1.0)
						{
							vector toSpot = (spotPos - myPos) * (1.0 / dist);
							vector velDir = m_vVel.Normalized();
							if (vector.Dot(velDir, toSpot) > 0.45)
								m_vAim = spotPos;
						}
					}
				}
			}
		}

		super.FlyBomb(dt, speed, g);
	}
}
