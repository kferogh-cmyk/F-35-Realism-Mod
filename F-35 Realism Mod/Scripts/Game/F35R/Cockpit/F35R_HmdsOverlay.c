//------------------------------------------------------------------------------------------------
//! Gen III HMDS DCS overlay extending Driftusy's `COC_F35_HMD`.
//! Adds SOFLAM laser target diamond + off-boresight cueing arrow, ballistic CCIP fall line &
//! impact pipper, CCRP release countdown, HOBS air-target & MADL fused-track cueing, Gen III
//! helmet integration, STOVL vertical-landing envelope cue, DCS telemetry readout, and priority
//! RWR/G-LOC banners.
//!
//! Vanilla Driftusy jets (`F35R_GetFlightModel() == null`) bypass completely.
//------------------------------------------------------------------------------------------------
modded class COC_F35_HMD
{
	//------------------------------------------------------------------------------------------------
	//! Developer telemetry / control deck toggle (default OFF).
	//! Bind action `F35_ToggleDebugTelemetry` (default keyboard F10; see Configs/System/chimeraInputCommon.conf
	//! and Configs/System/keyBindingMenu.conf under Settings > Controls > F-35 DCS Realism).
	protected bool m_bF35RDebugTelemetry;
	protected bool m_bF35RDebugInit;
	protected bool m_bF35RPrevDebugKey;

	//------------------------------------------------------------------------------------------------
	protected bool F35R_IsDebugTelemetry()
	{
		if (!m_bF35RDebugInit)
		{
			m_bF35RDebugInit = true;
			if (m_Flight)
			{
				F35R_FlightModelComponent fmInit = m_Flight.F35R_GetFlightModel();
				if (fmInit)
					m_bF35RDebugTelemetry = fmInit.DebugOverlayByDefault();
			}
		}

		return m_bF35RDebugTelemetry;
	}

	//------------------------------------------------------------------------------------------------
	protected void F35R_PollDebugToggle()
	{
		if (!m_Flight || !m_Flight.F35R_GetFlightModel())
			return;

		MenuManager menus = GetGame().GetMenuManager();
		if (menus && menus.IsAnyMenuOpen())
		{
			m_bF35RPrevDebugKey = true;
			return;
		}

		bool down = false;
		InputManager im = GetGame().GetInputManager();
		if (im)
		{
			im.ActivateContext("F35R_DebugContext");
			down = im.GetActionValue("F35_ToggleDebugTelemetry") > 0.5;
		}

		if (down && !m_bF35RPrevDebugKey)
			m_bF35RDebugTelemetry = !m_bF35RDebugTelemetry;

		m_bF35RPrevDebugKey = down;
	}

	//------------------------------------------------------------------------------------------------
	override void Update(float dt)
	{
		F35R_PollDebugToggle();
		super.Update(dt);
	}

	//------------------------------------------------------------------------------------------------
	//! Hide Driftusy's bottom-right control/coach deck on DCS jets unless the developer debug
	//! toggle is enabled. Vanilla Driftusy jets keep the stock behavior.
	override protected void DeckDraw(float dt)
	{
		if (m_Flight && m_Flight.F35R_GetFlightModel() && !F35R_IsDebugTelemetry())
		{
			if (m_wDeck)
				m_wDeck.SetVisible(false);

			m_fCoachFade = 0;
			m_fDeckTop = 0;
			return;
		}

		super.DeckDraw(dt);
	}

	//------------------------------------------------------------------------------------------------
	protected bool CheckPilotHelmet(out bool isGen3)
	{
		isGen3 = false;
		if (!m_Flight)
			return false;

		IEntity pilot = m_Flight.GetActivePilot();
		if (!pilot)
			return false;

		EquipedLoadoutStorageComponent ls = EquipedLoadoutStorageComponent.Cast(pilot.FindComponent(EquipedLoadoutStorageComponent));
		if (!ls)
			return false;

		IEntity head = ls.GetClothFromArea(LoadoutHeadCoverArea);
		if (!head || !head.GetPrefabData())
			return false;

		string pName = head.GetPrefabData().GetPrefabName();
		if (pName.Contains("Helmet_GenIII"))
		{
			isGen3 = true;
			return true;
		}

		return pName.Contains("COC_F35_PilotHelmet");
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawLaserSpotCue(WorkspaceWidget ws, BaseWorld world, F35R_EotsLaserComponent eots, float cx, float cy)
	{
		if (!eots || !eots.HasLaserSpot())
			return;

		vector spotPos = eots.GetLaserSpotPos();
		vector sp = ws.ProjWorldToScreen(spotPos, world);
		bool onScreen = sp[2] > 0 && sp[0] >= 30 && sp[0] <= m_fRefW - 30 && sp[1] >= 30 && sp[1] <= m_fRefH - 30;
		if (onScreen)
		{
			float sx = sp[0];
			float sy = sp[1];
			Line(m_aSym, sx, sy - 11, sx + 11, sy, C_FRIEND, 2.0);
			Line(m_aSym, sx + 11, sy, sx, sy + 11, C_FRIEND, 2.0);
			Line(m_aSym, sx, sy + 11, sx - 11, sy, C_FRIEND, 2.0);
			Line(m_aSym, sx - 11, sy, sx, sy - 11, C_FRIEND, 2.0);

			float km = Math.Round(eots.GetLaserSpotRangeM() * 0.01) * 0.1;
			Text(m_aSym, sx + 15, sy - 14, "LSR " + eots.GetLaserCodeString(), 13, C_FRIEND);
			Text(m_aSym, sx + 15, sy + 2, string.Format("%1 KM", km), 12, C_FRIEND);
			return;
		}

		vector dir2;
		if (!ViewDirection(spotPos, dir2))
			return;

		float ax = cx + dir2[0] * 160.0;
		float ay = cy + dir2[1] * 160.0;
		float tx = ax + dir2[0] * 18.0;
		float ty = ay + dir2[1] * 18.0;
		float px = -dir2[1] * 8.0;
		float py = dir2[0] * 8.0;

		Line(m_aSym, ax, ay, tx, ty, C_FRIEND, 2.2);
		Line(m_aSym, tx, ty, ax + dir2[0] * 6.0 + px, ay + dir2[1] * 6.0 + py, C_FRIEND, 2.0);
		Line(m_aSym, tx, ty, ax + dir2[0] * 6.0 - px, ay + dir2[1] * 6.0 - py, C_FRIEND, 2.0);
		Text(m_aSym, ax - 14, ay - 20, "LSR", 12, C_FRIEND);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawWeaponCcipCcrp(WorkspaceWidget ws, BaseWorld world, IEntity owner, F35R_EotsLaserComponent eots, float cx, float cy)
	{
		if (!eots || m_Flight.m_bWeightOnWheels || !m_Flight.HasFlag(COC_F35_FlightComponent.F_MASTERARM) || !m_Weapons || m_Weapons.GetSelectedType() != COC_F35_WeaponsComponent.TYPE_BOMB)
			return;

		vector impactPos;
		float tof = 0.0;
		if (eots.ComputeBombCcip(impactPos, tof))
		{
			vector ip = ws.ProjWorldToScreen(impactPos, world);
			if (ip[2] > 0 && ip[0] >= 10 && ip[0] <= m_fRefW - 10 && ip[1] >= 10 && ip[1] <= m_fRefH - 10)
			{
				Circle(m_aSym, ip[0], ip[1], 10.0, C_MAIN, 1.8, 12);
				Line(m_aSym, ip[0] - 2, ip[1], ip[0] + 2, ip[1], C_MAIN, 2.0);

				vector vel = m_Flight.GetVelocity();
				if (vel.Length() > 15.0)
				{
					vector eye = owner.CoordToParent(Vector(0, 2.9, 6.1));
					vector fpm = ws.ProjWorldToScreen(eye + vel.Normalized() * 2000.0, world);
					if (fpm[2] > 0)
						Line(m_aSym, fpm[0], fpm[1], ip[0], ip[1], C_DIM, 1.4);
				}
			}
		}

		if (!eots.HasLaserSpot())
			return;

		float ttr = 0.0;
		float sr = 0.0;
		if (!eots.ComputeCcrpCue(eots.GetLaserSpotPos(), ttr, sr))
			return;

		int ccrpCol = C_MAIN;
		string ccrpTxt = string.Format("CCRP TTR: %1 S", Math.Round(ttr * 10.0) * 0.1);
		if (ttr <= 1.5 && ttr >= -1.0)
		{
			ccrpCol = C_WARN;
			ccrpTxt = "CCRP RELEASE";
		}
		Text(m_aSym, cx - 58, cy + 128, ccrpTxt, 16, ccrpCol);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawHobsLockCue(WorkspaceWidget ws, BaseWorld world, IEntity owner, float cx, float cy)
	{
		if (!m_Weapons || !m_Weapons.m_LockTarget || m_Weapons.IsGroundLock())
			return;

		int wType = m_Weapons.GetSelectedType();
		if (!m_Flight.HasFlag(COC_F35_FlightComponent.F_MASTERARM) || (wType != COC_F35_WeaponsComponent.TYPE_IR && wType != COC_F35_WeaponsComponent.TYPE_RADAR))
			return;

		vector ownPos = owner.GetOrigin();
		vector ownFwd = owner.VectorToParent(vector.Forward);
		vector tPos = m_Weapons.m_LockTarget.GetOrigin();
		vector toT = tPos - ownPos;
		float tDist = toT.Length();
		if (tDist <= 1.0)
			return;

		float offNoseDeg = Math.Acos(Math.Clamp(vector.Dot(toT * (1.0 / tDist), ownFwd), -1.0, 1.0)) * Math.RAD2DEG;
		int tCol = C_WARN;
		string lTag = "TRK";
		if (m_Weapons.HasLock())
		{
			tCol = C_RED;
			lTag = "LOCK";
		}

		vector tp = ws.ProjWorldToScreen(tPos, world);
		if (tp[2] > 0 && tp[0] >= 36 && tp[0] <= m_fRefW - 36 && tp[1] >= 36 && tp[1] <= m_fRefH - 36)
		{
			if (offNoseDeg > 18.0)
			{
				vector bs = ws.ProjWorldToScreen(ownPos + ownFwd * 2000.0, world);
				if (bs[2] > 0)
					Line(m_aSym, bs[0], bs[1], tp[0], tp[1], C_DIM, 1.4);
				Text(m_aSym, tp[0] + 18, tp[1] - 22, string.Format("HOBS %1", Math.Round(offNoseDeg)), 12, tCol);
			}
			Line(m_aSym, tp[0], tp[1] - 14, tp[0] + 14, tp[1], tCol, 2.2);
			Line(m_aSym, tp[0] + 14, tp[1], tp[0], tp[1] + 14, tCol, 2.2);
			Line(m_aSym, tp[0], tp[1] + 14, tp[0] - 14, tp[1], tCol, 2.2);
			Line(m_aSym, tp[0] - 14, tp[1], tp[0], tp[1] - 14, tCol, 2.2);
			Text(m_aSym, tp[0] + 18, tp[1] - 6, string.Format("%1 %2KM", lTag, Math.Round(tDist * 0.01) * 0.1), 12, tCol);
			return;
		}

		vector d2;
		if (!ViewDirection(tPos, d2))
			return;

		float ax = cx + d2[0] * 190.0;
		float ay = cy + d2[1] * 190.0;
		float tipX = ax + d2[0] * 20.0;
		float tipY = ay + d2[1] * 20.0;
		float px = -d2[1] * 9.0;
		float py = d2[0] * 9.0;
		Line(m_aSym, ax, ay, tipX, tipY, tCol, 2.4);
		Line(m_aSym, tipX, tipY, ax + d2[0] * 6.0 + px, ay + d2[1] * 6.0 + py, tCol, 2.2);
		Line(m_aSym, tipX, tipY, ax + d2[0] * 6.0 - px, ay + d2[1] * 6.0 - py, tCol, 2.2);
		Text(m_aSym, ax - 22, ay - 22, string.Format("%1 %2", lTag, Math.Round(offNoseDeg)), 12, tCol);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawSecondaryAirTracks(WorkspaceWidget ws, BaseWorld world, IEntity owner, F35R_SensorSuiteComponent sens)
	{
		if (!sens)
			return;

		vector ownPos = owner.GetOrigin();
		int drawn = 0;
		array<ref RDF_RadarTrack> rTracks = sens.GetTracks();
		if (rTracks)
		{
			foreach (RDF_RadarTrack rt : rTracks)
			{
				if (drawn >= 6)
					break;
				if (!rt)
					continue;
				vector rp = rt.m_FilteredPosition;
				if (rp[1] <= world.GetSurfaceY(rp[0], rp[2]) + 12.0 || vector.Distance(ownPos, rp) > 25000.0)
					continue;
				vector spR = ws.ProjWorldToScreen(rp, world);
				if (spR[2] > 0 && spR[0] >= 28 && spR[0] <= m_fRefW - 28 && spR[1] >= 28 && spR[1] <= m_fRefH - 28)
				{
					Line(m_aSym, spR[0], spR[1] - 8, spR[0] + 8, spR[1], C_WARN, 1.5);
					Line(m_aSym, spR[0] + 8, spR[1], spR[0], spR[1] + 8, C_WARN, 1.5);
					Line(m_aSym, spR[0], spR[1] + 8, spR[0] - 8, spR[1], C_WARN, 1.5);
					Line(m_aSym, spR[0] - 8, spR[1], spR[0], spR[1] - 8, C_WARN, 1.5);
					Text(m_aSym, spR[0] + 10, spR[1] - 6, "RDR", 10, C_WARN);
					drawn++;
				}
			}
		}

		array<ref RDF_RadarDatalinkTrack> mTracks = sens.GetMadlTracks();
		if (mTracks)
		{
			foreach (RDF_RadarDatalinkTrack mt : mTracks)
			{
				if (drawn >= 6)
					break;
				if (!mt)
					continue;
				vector mp = mt.m_WorldPos;
				if (mp[1] <= world.GetSurfaceY(mp[0], mp[2]) + 12.0 || vector.Distance(ownPos, mp) > 25000.0)
					continue;
				vector spM = ws.ProjWorldToScreen(mp, world);
				if (spM[2] > 0 && spM[0] >= 28 && spM[0] <= m_fRefW - 28 && spM[1] >= 28 && spM[1] <= m_fRefH - 28)
				{
					Line(m_aSym, spM[0], spM[1] - 8, spM[0] + 8, spM[1] + 6, C_FRIEND, 1.5);
					Line(m_aSym, spM[0] + 8, spM[1] + 6, spM[0] - 8, spM[1] + 6, C_FRIEND, 1.5);
					Line(m_aSym, spM[0] - 8, spM[1] + 6, spM[0], spM[1] - 8, C_FRIEND, 1.5);
					Text(m_aSym, spM[0] + 10, spM[1] - 6, "MDL", 10, C_FRIEND);
					drawn++;
				}
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawPaAoABracket(WorkspaceWidget ws, BaseWorld world, IEntity owner, F35R_FlightModelComponent fm)
	{
		if (fm.GetClawMode() != 2 || m_Flight.m_bWeightOnWheels || m_Flight.m_fGearAnim >= 0.5)
			return;

		vector velPa = m_Flight.GetVelocity();
		if (velPa.Length() <= 15.0)
			return;

		vector eyePa = owner.CoordToParent(Vector(0, 2.9, 6.1));
		vector fpmPa = ws.ProjWorldToScreen(eyePa + velPa.Normalized() * 2000.0, world);
		if (fpmPa[2] <= 0)
			return;

		float fx = fpmPa[0];
		float fy = fpmPa[1];
		float onSpeedDeg = fm.GetOnSpeedAoADeg();
		float aoaNowDeg = m_Flight.m_fAoA * Math.RAD2DEG;
		float brY = fy + Math.Clamp((onSpeedDeg - aoaNowDeg) * 9.0, -95.0, 95.0);
		float brX = fx - 38.0;

		Line(m_aSym, brX, brY - 14, brX, brY + 14, C_MAIN, 2.0);
		Line(m_aSym, brX, brY - 14, brX + 9, brY - 14, C_MAIN, 2.0);
		Line(m_aSym, brX, brY, brX + 7, brY, C_MAIN, 2.0);
		Line(m_aSym, brX, brY + 14, brX + 9, brY + 14, C_MAIN, 2.0);

		if (aoaNowDeg > onSpeedDeg + 1.5)
			Text(m_aSym, brX - 18, fy - 12, "^", 18, C_WARN);
		else if (aoaNowDeg < onSpeedDeg - 1.5)
			Text(m_aSym, brX - 18, fy - 12, "v", 18, C_FRIEND);
		else
			Text(m_aSym, brX - 18, fy - 12, "O", 16, C_MAIN);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawDcsTelemetry(F35R_FlightModelComponent fm, F35R_SystemsManagerComponent sysH, F35R_SensorSuiteComponent sens, F35R_PhysiologyComponent phys, float cx, float cy)
	{
		int clawMode = fm.GetClawMode();

		// Bottom-left DCS flight telemetry strip is a developer overlay: hidden by default so the
		// cockpit stays clean (real readouts live on the PCD/HMDS/cockpit panel). Toggle with
		// F35_ToggleDebugTelemetry (default F10) or the DebugOverlayByDefault prefab attribute.
		if (F35R_IsDebugTelemetry())
		{
			if (m_Flight.m_fStovlBlend > 0.05 || m_Flight.m_fGearAnim < 0.5)
			{
				float marginKn = fm.GetHoverThrustMargin() * 0.001;
				if (marginKn < 0.0)
					Text(m_aSym, 48, m_fRefH - 120, string.Format("VL OVWT - SRVL  %1 kN", Math.Round(marginKn)), 16, C_RED);
				else
					Text(m_aSym, 48, m_fRefH - 120, string.Format("VL OK  +%1 kN", Math.Round(marginKn)), 16, C_MAIN);
			}

			float telX = 48.0;
			float telY = cy - 72.0;
			Text(m_aSym, telX, telY, string.Format("M %1", Math.Round(fm.GetMach() * 100.0) * 0.01), 15, C_MAIN);
			Text(m_aSym, telX, telY + 20, string.Format("CAS %1", Math.Round(fm.GetCasKts())), 15, C_MAIN);
			Text(m_aSym, telX, telY + 40, string.Format("AOA %1", Math.Round(m_Flight.m_fAoA * Math.RAD2DEG * 10.0) * 0.1), 15, C_MAIN);
			Text(m_aSym, telX, telY + 60, string.Format("G %1 / +%2", Math.Round(m_Flight.m_fG * 10.0) * 0.1, Math.Round(fm.GetActiveGLimit() * 10.0) * 0.1), 15, C_MAIN);

			string clawStr = "UA";
			if (clawMode == 0) clawStr = "GND";
			else if (clawMode == 2) clawStr = "PA";
			else if (clawMode == 3) clawStr = "STOVL";
			else if (clawMode == 4) clawStr = "PRO";

			int clawCol = C_MAIN;
			if (fm.IsGLimiting() && m_fBlink < 0.5) { clawStr = clawStr + " G-LIM"; clawCol = C_WARN; }
			else if (fm.IsAoALimiting() && m_fBlink < 0.5) { clawStr = clawStr + " AOA-LIM"; clawCol = C_WARN; }
			Text(m_aSym, telX, telY + 84, "CLAW: " + clawStr, 14, clawCol);

			int thrStage = m_Flight.F35R_GetThrottleStage();
			string thrStr = "IDLE";
			int thrCol = C_DIM;
			if (thrStage == 1) { thrStr = string.Format("DRY %1%%", Math.Round(Math.Clamp(m_Flight.m_fThrottleLever, 0.0, 1.0) * 100.0)); thrCol = C_MAIN; }
			else if (thrStage == 2) { thrStr = "MIL DET"; thrCol = C_MAIN; }
			else if (thrStage >= 3) { thrStr = string.Format("AB %1", thrStage - 2); thrCol = C_WARN; }
			Text(m_aSym, telX, telY + 104, "THR: " + thrStr, 14, thrCol);

			float wDir = Math.Round(fm.GetWindDirDeg());
			while (wDir < 0.0) wDir += 360.0;
			while (wDir >= 360.0) wDir -= 360.0;
			Text(m_aSym, telX, telY + 124, string.Format("WND: %1/%2 KT", wDir, Math.Round(fm.GetWindKts())), 13, C_DIM);

			if (clawMode == 1 && !m_Flight.m_bWeightOnWheels)
			{
				float psVal = Math.Round(fm.GetSpecificExcessPower());
				if (psVal < 0.0)
					Text(m_aSym, telX, telY + 144, string.Format("PS %1", psVal), 13, C_WARN);
				else
					Text(m_aSym, telX, telY + 144, string.Format("PS +%1", psVal), 13, C_MAIN);
			}

			if (m_Flight.m_fStovlBlend > 0.02)
			{
				Text(m_aSym, telX, telY + 164, string.Format("NZL %1 FAN %2%%", Math.Round(fm.GetNozzleAngleDeg()), Math.Round(fm.GetLiftFanAuthority() * 100.0)), 13, C_DIM);
				float lfKn = Math.Round(fm.GetLiftFanThrustN() * 0.01) * 0.1;
				float bsmKn = Math.Round(fm.Get3BsmThrustN() * 0.01) * 0.1;
				float rpL = Math.Round(fm.GetRollPostThrustLN() * 0.01) * 0.1;
				float rpR = Math.Round(fm.GetRollPostThrustRN() * 0.01) * 0.1;
				Text(m_aSym, telX, telY + 184, string.Format("LF %1 3B %2 RP %3/%4", lfKn, bsmKn, rpL, rpR), 12, C_DIM);
			}
			Text(m_aSym, telX, telY + 204, string.Format("CG %1%% MAC", Math.Round(fm.GetCgMacPct() * 10.0) * 0.1), 12, C_DIM);
		}

		// Operational warnings stay active in both modes.
		if (sysH && (sysH.GetActiveCautions() & F35R_SystemsManagerComponent.CAUT_BINGO) != 0 && m_fBlink < 0.5)
			Text(m_aSym, cx - 48, 152, "BINGO FUEL", 18, C_WARN);

		if (sens && sens.GetMaxRwrLevel() >= 3 && m_fBlink < 0.5)
			Text(m_aSym, cx - 50, 96, "RWR LOCK", 22, C_RED);
		else if (sens && sens.GetMaxRwrLevel() == 2 && m_fBlink < 0.5)
			Text(m_aSym, cx - 44, 96, "RWR TRK", 20, C_WARN);

		if (phys && phys.IsGLoc())
			Text(m_aSym, cx - 40, cy - 10, "G-LOC", 26, C_RED);
		else if (phys && phys.GetHypoxia() > 0.25)
			Text(m_aSym, cx - 44, 124, "HYPOXIA", 18, C_WARN);
	}

	//------------------------------------------------------------------------------------------------
	//! Session 2: compact DCS hover tooltip + debug hotspot wireframe markers.
	//! Tooltip appears only while cursor mode is active and hovering an interactive control.
	//! Hitbox/PCD corner markers appear only when Session 1's debug telemetry toggle is ON.
	protected void DrawClickableCockpitHud(WorkspaceWidget ws, BaseWorld world, IEntity owner, F35R_SystemsManagerComponent sysH, float cx, float cy)
	{
		F35R_ClickableCockpit click = sysH.GetClickableCockpit();
		if (click && click.HasHover() && click.IsCursorMode())
		{
			int mx = 0;
			int my = 0;
			WidgetManager.GetMousePos(mx, my);
			float mxF = mx;
			float myF = my;
			float tx = ws.DPIUnscale(mxF) + 16.0;
			float ty = ws.DPIUnscale(myF) - 22.0;
			if (tx < 20.0) tx = 20.0;
			if (tx > m_fRefW - 260.0) tx = m_fRefW - 260.0;
			if (ty < 28.0) ty = 28.0;
			if (ty > m_fRefH - 40.0) ty = m_fRefH - 40.0;

			string txt = "[" + click.GetHoverLabel() + "] - " + click.GetHoverState();
			Line(m_aSym, tx - 6.0, ty - 4.0, tx + 190.0, ty - 4.0, C_DIM, 1.0);
			Text(m_aSym, tx, ty, txt, 13, C_MAIN);
		}

		if (!F35R_IsDebugTelemetry())
			return;

		// PCD quad wireframe (exact exported corner manifest)
		vector pTL = ws.ProjWorldToScreen(owner.CoordToParent(F35R_CockpitHotspots.PCD_TL), world);
		vector pTR = ws.ProjWorldToScreen(owner.CoordToParent(F35R_CockpitHotspots.PCD_TR), world);
		vector pBR = ws.ProjWorldToScreen(owner.CoordToParent(F35R_CockpitHotspots.PCD_BR), world);
		vector pBL = ws.ProjWorldToScreen(owner.CoordToParent(F35R_CockpitHotspots.PCD_BL), world);
		if (pTL[2] > 0 && pTR[2] > 0 && pBR[2] > 0 && pBL[2] > 0)
		{
			Line(m_aSym, pTL[0], pTL[1], pTR[0], pTR[1], C_FRIEND, 1.2);
			Line(m_aSym, pTR[0], pTR[1], pBR[0], pBR[1], C_FRIEND, 1.2);
			Line(m_aSym, pBR[0], pBR[1], pBL[0], pBL[1], C_FRIEND, 1.2);
			Line(m_aSym, pBL[0], pBL[1], pTL[0], pTL[1], C_FRIEND, 1.2);
		}

		int hovered = -1;
		if (click)
			hovered = click.GetHoverId();
		for (int i = 0; i < F35R_CockpitHotspots.COUNT; i++)
		{
			vector sp = ws.ProjWorldToScreen(owner.CoordToParent(F35R_CockpitHotspots.PosOf(i)), world);
			if (sp[2] <= 0 || sp[0] < 8.0 || sp[0] > m_fRefW - 8.0 || sp[1] < 8.0 || sp[1] > m_fRefH - 8.0)
				continue;

			int col = C_DIM;
			if (i == hovered)
				col = C_WARN;

			Line(m_aSym, sp[0] - 6.0, sp[1], sp[0] + 6.0, sp[1], col, 1.2);
			Line(m_aSym, sp[0], sp[1] - 6.0, sp[0], sp[1] + 6.0, col, 1.2);
		}
	}

	//------------------------------------------------------------------------------------------------
	override protected void DrawSymbology()
	{
		super.DrawSymbology();

		if (!m_Flight || !m_wSym)
			return;

		F35R_FlightModelComponent fm = m_Flight.F35R_GetFlightModel();
		if (!fm)
			return;

		IEntity owner = m_Flight.GetOwner();
		if (!owner)
			return;

		WorkspaceWidget ws = GetGame().GetWorkspace();
		BaseWorld world = owner.GetWorld();
		if (!ws || !world)
			return;

		F35R_EotsLaserComponent eots = m_Flight.F35R_GetEots();
		F35R_SensorSuiteComponent sens = m_Flight.F35R_GetSensors();
		F35R_PhysiologyComponent phys = m_Flight.F35R_GetPhysiology();
		F35R_SystemsManagerComponent sysH = m_Flight.F35R_GetSystems();

		float cx = m_fRefW * 0.5;
		float cy = m_fRefH * 0.5;

		bool isGen3Helmet = false;
		bool wearsF35Helmet = CheckPilotHelmet(isGen3Helmet);
		bool hobsAllowed = true;
		if (sysH && sysH.RequiresHmdsHelmet() && !wearsF35Helmet)
			hobsAllowed = false;

		if (isGen3Helmet)
			Text(m_aSym, m_fRefW - 124, 48, "HMDS III", 13, C_FRIEND);
		else if (!hobsAllowed)
			Text(m_aSym, cx - 64, 72, "NO HMDS HELMET", 14, C_WARN);

		DrawLaserSpotCue(ws, world, eots, cx, cy);
		DrawWeaponCcipCcrp(ws, world, owner, eots, cx, cy);
		if (hobsAllowed && !m_Flight.m_bWeightOnWheels)
		{
			DrawHobsLockCue(ws, world, owner, cx, cy);
			DrawSecondaryAirTracks(ws, world, owner, sens);
		}
		DrawPaAoABracket(ws, world, owner, fm);
		DrawDcsTelemetry(fm, sysH, sens, phys, cx, cy);
		DrawClickableCockpitHud(ws, world, owner, sysH, cx, cy);

		m_wSym.SetDrawCommands(m_aSym);
	}
}
