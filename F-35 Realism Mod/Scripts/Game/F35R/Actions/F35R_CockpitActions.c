//------------------------------------------------------------------------------------------------
//! First-person cockpit actions for the DCS F-35B (bound directly to F35_EFM & F35R_SystemsManagerComponent).
//! Complements Alt+C direct mouse clicking with high-G / VR / action-wheel accessibility.
//------------------------------------------------------------------------------------------------
class F35R_RightPanelSwitchAction : ScriptedUserAction
{
	override bool HasLocalEffectOnlyScript() { return true; }

	override bool CanBeShownScript(IEntity user)
	{
		if (!user || !GetOwner()) return false;
		F35EFM_ControllerComponent efm = F35EFM_ControllerComponent.Cast(GetOwner().FindComponent(F35EFM_ControllerComponent));
		if (!efm || !efm.IsLocalPlayerPilot() || efm.GetPilotEntity() != user) return false;
		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(GetOwner().FindComponent(F35R_SystemsManagerComponent));
		return sys && sys.GetRightPanel() && sys.GetRightPanel().GetLookedSwitch() != -1;
	}

	override bool CanBePerformedScript(IEntity user) { return CanBeShownScript(user); }

	override bool GetActionNameScript(out string outName)
	{
		if (!GetOwner()) return false;
		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(GetOwner().FindComponent(F35R_SystemsManagerComponent));
		if (!sys || !sys.GetRightPanel()) return false;
		int idx = sys.GetRightPanel().GetLookedSwitch();
		if (idx == -1) return false;
		outName = "Console: " + sys.GetRightPanel().GetSwitchLabel(idx);
		return true;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!pOwnerEntity) return;
		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(pOwnerEntity.FindComponent(F35R_SystemsManagerComponent));
		if (!sys || !sys.GetRightPanel()) return;
		int idx = sys.GetRightPanel().GetLookedSwitch();
		if (idx != -1) sys.GetRightPanel().ActivateSwitch(idx);
	}
}

class F35R_PcdModeAction : ScriptedUserAction
{
	override bool HasLocalEffectOnlyScript() { return true; }

	override bool CanBeShownScript(IEntity user)
	{
		if (!user || !GetOwner()) return false;
		F35EFM_ControllerComponent efm = F35EFM_ControllerComponent.Cast(GetOwner().FindComponent(F35EFM_ControllerComponent));
		if (!efm || !efm.IsLocalPlayerPilot() || efm.GetPilotEntity() != user) return false;
		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(GetOwner().FindComponent(F35R_SystemsManagerComponent));
		return sys && sys.GetLocalPcd() != null;
	}

	override bool CanBePerformedScript(IEntity user) { return CanBeShownScript(user); }

	override bool GetActionNameScript(out string outName)
	{
		if (!GetOwner()) return false;
		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(GetOwner().FindComponent(F35R_SystemsManagerComponent));
		if (!sys || !sys.GetLocalPcd()) return false;
		outName = "PCD Layout (" + sys.GetLocalPcd().GetLayoutName() + ")";
		return true;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!pOwnerEntity) return;
		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(pOwnerEntity.FindComponent(F35R_SystemsManagerComponent));
		if (sys && sys.GetLocalPcd()) sys.GetLocalPcd().CycleLayoutMode();
	}
}

class F35R_PcdBrightAction : ScriptedUserAction
{
	override bool HasLocalEffectOnlyScript() { return true; }

	override bool CanBeShownScript(IEntity user)
	{
		if (!user || !GetOwner()) return false;
		F35EFM_ControllerComponent efm = F35EFM_ControllerComponent.Cast(GetOwner().FindComponent(F35EFM_ControllerComponent));
		if (!efm || !efm.IsLocalPlayerPilot() || efm.GetPilotEntity() != user) return false;
		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(GetOwner().FindComponent(F35R_SystemsManagerComponent));
		return sys && sys.GetLocalPcd() != null;
	}

	override bool CanBePerformedScript(IEntity user) { return CanBeShownScript(user); }

	override bool GetActionNameScript(out string outName)
	{
		if (!GetOwner()) return false;
		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(GetOwner().FindComponent(F35R_SystemsManagerComponent));
		if (!sys || !sys.GetLocalPcd()) return false;
		outName = "PCD Brightness (" + sys.GetLocalPcd().GetBrightnessName() + ")";
		return true;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!pOwnerEntity) return;
		F35R_SystemsManagerComponent sys = F35R_SystemsManagerComponent.Cast(pOwnerEntity.FindComponent(F35R_SystemsManagerComponent));
		if (sys && sys.GetLocalPcd()) sys.GetLocalPcd().CycleBrightnessMode();
	}
}

class F35R_PcdBrightRotaryAction : SCR_AdjustSignalAction
{
	protected F35R_SystemsManagerComponent m_Systems;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		super.Init(pOwnerEntity, pManagerComponent);
		m_Systems = F35R_SystemsManagerComponent.Cast(pOwnerEntity.FindComponent(F35R_SystemsManagerComponent));
	}

	override bool CanBeShownScript(IEntity user)
	{
		if (!user || !GetOwner()) return false;
		F35EFM_ControllerComponent efm = F35EFM_ControllerComponent.Cast(GetOwner().FindComponent(F35EFM_ControllerComponent));
		if (!efm || !efm.IsLocalPlayerPilot() || efm.GetPilotEntity() != user) return false;
		return super.CanBeShownScript(user);
	}

	override protected bool OnSaveActionData(ScriptBitWriter writer)
	{
		bool result = super.OnSaveActionData(writer);
		F35R_ApplyPcdBrightness();
		return result;
	}

	override protected bool OnLoadActionData(ScriptBitReader reader)
	{
		bool result = super.OnLoadActionData(reader);
		F35R_ApplyPcdBrightness();
		return result;
	}

	override protected bool OnRplSave(ScriptBitWriter writer)
	{
		super.OnRplSave(writer);
		writer.WriteFloat(m_fTargetValue);
		return true;
	}

	override protected bool OnRplLoad(ScriptBitReader reader)
	{
		super.OnRplLoad(reader);
		reader.ReadFloat(m_fTargetValue);
		SetSignalValue(m_fTargetValue);
		F35R_ApplyPcdBrightness();
		return true;
	}

	protected void F35R_ApplyPcdBrightness()
	{
		if (!m_Systems || !m_Systems.GetLocalPcd()) return;
		int mode = Math.ClampInt(Math.Round(SCR_GetCurrentValue()), 0, 2);
		m_Systems.GetLocalPcd().SetBrightnessMode(mode);
	}
}
