-- Simple invariant: if uid is 0, mapping is identity
def mapUid (u : Nat) : Nat := if u = 0 then 0 else u

theorem mapUid_zero : mapUid 0 = 0 := by
  simp [mapUid]

-- Cleanup safety: if workdir contains newroot, do not remove it
def safeCleanup (hasNewroot : Bool) : Bool := !hasNewroot
theorem safeCleanup_true_when_no_newroot : safeCleanup false = true := by
  simp [safeCleanup]
