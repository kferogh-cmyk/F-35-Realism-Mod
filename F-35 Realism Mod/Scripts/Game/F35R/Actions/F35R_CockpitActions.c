//------------------------------------------------------------------------------------------------
//! First-person clickable cockpit actions for the DCS F-35B:
//!  - `F35R_PcdTouchAction`: clicks the hovered button on the 20x8" PCD touchscreen
//!  - `F35R_RightPanelSwitchAction`: flips the looked-at physical switch on the right console
//!
//! Both actions are local-effect triggers (`HasLocalEffectOnlyScript() = true`) that dispatch
//! server-authoritative RPCs via `F35R_SystemsManagerComponent` / `COC_F35_FlightComponent`.
//------------------------------------------------------------------------------------------------
class F35R_PcdTouchAction : ScriptedUserAction
{
	//------------------------------------------------------------------------------------------------
	override bool HasLocalEffectOnlyScript()
	{
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		if (!user)
			return false;

		IEntity owner = GetOwner();
		if (!owner)
			return false;

		COC_F35_FlightComponent flight = COC_F35_FlightComponent.Cast(owner.FindComponent(COC_F35_FlightComponent));
		if (!flight || !flight.IsLocalPilot() || flight.GetActivePilot() != user)
			return false;

		ChimeraCharacter ch = ChimeraCharacter.Cast(user);
		if (!ch || !ch.GetCharacterController() || ch.GetCharacterController().IsInThirdPersonView())
			return false;

		F35R_SystemsManagerComponent sys = flight.F35R_GetSystems();
		if (!sys)
			return false;

		COC_F35_PCD pcd = sys.GetLocalPcd();
		return pcd && pcd.HasHoveredHotspot();
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		return CanBeShownScript(user);
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		IEntity owner = GetOwner();
		if (!owner)
			return false;

		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(owner.FindComponent(F35R_SystemsManagerComponent));
		if (!sys || !sys.GetLocalPcd())
			return false;

		outName = "PCD: " + sys.GetLocalPcd().GetHoveredLabel();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!pOwnerEntity)
			return;

		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(pOwnerEntity.FindComponent(F35R_SystemsManagerComponent));
		if (sys && sys.GetLocalPcd())
			sys.GetLocalPcd().TriggerHoveredTouch();
	}
}

//------------------------------------------------------------------------------------------------
class F35R_RightPanelSwitchAction : ScriptedUserAction
{
	//------------------------------------------------------------------------------------------------
	override bool HasLocalEffectOnlyScript()
	{
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		if (!user)
			return false;

		IEntity owner = GetOwner();
		if (!owner)
			return false;

		COC_F35_FlightComponent flight = COC_F35_FlightComponent.Cast(owner.FindComponent(COC_F35_FlightComponent));
		if (!flight || !flight.IsLocalPilot() || flight.GetActivePilot() != user)
			return false;

		ChimeraCharacter ch = ChimeraCharacter.Cast(user);
		if (!ch || !ch.GetCharacterController() || ch.GetCharacterController().IsInThirdPersonView())
			return false;

		F35R_SystemsManagerComponent sys = flight.F35R_GetSystems();
		if (!sys || !sys.GetRightPanel())
			return false;

		return sys.GetRightPanel().GetLookedSwitch() != -1;
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		return CanBeShownScript(user);
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		IEntity owner = GetOwner();
		if (!owner)
			return false;

		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(owner.FindComponent(F35R_SystemsManagerComponent));
		if (!sys || !sys.GetRightPanel())
			return false;

		int idx = sys.GetRightPanel().GetLookedSwitch();
		if (idx == -1)
			return false;

		outName = "Console: " + sys.GetRightPanel().GetSwitchLabel(idx);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!pOwnerEntity)
			return;

		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(pOwnerEntity.FindComponent(F35R_SystemsManagerComponent));
		if (!sys || !sys.GetRightPanel())
			return;

		int idx = sys.GetRightPanel().GetLookedSwitch();
		if (idx != -1)
			sys.GetRightPanel().ActivateSwitch(idx);
	}
}

//------------------------------------------------------------------------------------------------
//! High-G fallback cockpit action: cycles PCD panoramic layout (`4P -> 2H -> WIDE`).
//------------------------------------------------------------------------------------------------
class F35R_PcdModeAction : ScriptedUserAction
{
	override bool HasLocalEffectOnlyScript()
	{
		return true;
	}

	override bool CanBeShownScript(IEntity user)
	{
		if (!user || !GetOwner())
			return false;
		COC_F35_FlightComponent flight = COC_F35_FlightComponent.Cast(GetOwner().FindComponent(COC_F35_FlightComponent));
		if (!flight || !flight.IsLocalPilot() || flight.GetActivePilot() != user)
			return false;
		F35R_SystemsManagerComponent sys = flight.F35R_GetSystems();
		return sys && sys.GetLocalPcd() != null;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		return CanBeShownScript(user);
	}

	override bool GetActionNameScript(out string outName)
	{
		IEntity owner = GetOwner();
		if (!owner)
			return false;
		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(owner.FindComponent(F35R_SystemsManagerComponent));
		if (!sys || !sys.GetLocalPcd())
			return false;
		outName = "PCD Layout (" + sys.GetLocalPcd().GetLayoutName() + ")";
		return true;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!pOwnerEntity)
			return;
		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(pOwnerEntity.FindComponent(F35R_SystemsManagerComponent));
		if (sys && sys.GetLocalPcd())
			sys.GetLocalPcd().CycleLayoutMode();
	}
}

//------------------------------------------------------------------------------------------------
//! High-G fallback cockpit action: cycles PCD lighting theme (`DAY -> NGT -> NVG`).
//------------------------------------------------------------------------------------------------
class F35R_PcdBrightAction : ScriptedUserAction
{
	override bool HasLocalEffectOnlyScript()
	{
		return true;
	}

	override bool CanBeShownScript(IEntity user)
	{
		if (!user || !GetOwner())
			return false;
		COC_F35_FlightComponent flight = COC_F35_FlightComponent.Cast(GetOwner().FindComponent(COC_F35_FlightComponent));
		if (!flight || !flight.IsLocalPilot() || flight.GetActivePilot() != user)
			return false;
		F35R_SystemsManagerComponent sys = flight.F35R_GetSystems();
		return sys && sys.GetLocalPcd() != null;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		return CanBeShownScript(user);
	}

	override bool GetActionNameScript(out string outName)
	{
		IEntity owner = GetOwner();
		if (!owner)
			return false;
		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(owner.FindComponent(F35R_SystemsManagerComponent));
		if (!sys || !sys.GetLocalPcd())
			return false;
		outName = "PCD Brightness (" + sys.GetLocalPcd().GetBrightnessName() + ")";
		return true;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!pOwnerEntity)
			return;
		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(pOwnerEntity.FindComponent(F35R_SystemsManagerComponent));
		if (sys && sys.GetLocalPcd())
			sys.GetLocalPcd().CycleBrightnessMode();
	}
}

//------------------------------------------------------------------------------------------------
//! Scroll-wheel PCD brightness rotary (`DAY -> NGT -> NVG`) using the vanilla `SCR_AdjustSignalAction`
//! base class (mouse wheel, value range, step rounding and MP replication come from the base class).
//! Prefab setup: add this action to the jet's action context and configure the adjust range 0..2, step 1
//! in the SCR_AdjustSignalAction attributes. The same four replication hooks used by
//! `GTG_SOFLAM_TripodHeightAction` / `ACE_TacticalLadder_ExtendLadderAction` push the replicated
//! signal value into the local PCD on every machine.
//------------------------------------------------------------------------------------------------
class F35R_PcdBrightRotaryAction : SCR_AdjustSignalAction
{
	protected F35R_SystemsManagerComponent m_Systems;

	//------------------------------------------------------------------------------------------------
	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		super.Init(pOwnerEntity, pManagerComponent);
		m_Systems = F35R_SystemsManagerComponent.Cast(pOwnerEntity.FindComponent(F35R_SystemsManagerComponent));
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		if (!user || !GetOwner())
			return false;

		COC_F35_FlightComponent flight = COC_F35_FlightComponent.Cast(GetOwner().FindComponent(COC_F35_FlightComponent));
		if (!flight || !flight.IsLocalPilot() || flight.GetActivePilot() != user)
			return false;

		return super.CanBeShownScript(user);
	}

	//------------------------------------------------------------------------------------------------
	override protected bool OnSaveActionData(ScriptBitWriter writer)
	{
		bool result = super.OnSaveActionData(writer);
		F35R_ApplyPcdBrightness();
		return result;
	}

	//------------------------------------------------------------------------------------------------
	override protected bool OnLoadActionData(ScriptBitReader reader)
	{
		bool result = super.OnLoadActionData(reader);
		F35R_ApplyPcdBrightness();
		return result;
	}

	//------------------------------------------------------------------------------------------------
	override protected bool OnRplSave(ScriptBitWriter writer)
	{
		super.OnRplSave(writer);
		writer.WriteFloat(m_fTargetValue);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override protected bool OnRplLoad(ScriptBitReader reader)
	{
		super.OnRplLoad(reader);
		reader.ReadFloat(m_fTargetValue);
		SetSignalValue(m_fTargetValue);
		F35R_ApplyPcdBrightness();
		return true;
	}

	//------------------------------------------------------------------------------------------------
	protected void F35R_ApplyPcdBrightness()
	{
		if (!m_Systems)
			return;

		COC_F35_PCD pcd = m_Systems.GetLocalPcd();
		if (!pcd)
			return;

		int mode = Math.ClampInt(Math.Round(SCR_GetCurrentValue()), 0, 2);
		pcd.SetBrightnessMode(mode);
	}
}
