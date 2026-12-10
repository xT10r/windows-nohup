import cpp

/** Direct filesystem APIs must not bypass the reviewed local-file opener. */
predicate fileBoundaryBypass(FunctionCall call) {
  call.getTarget().hasGlobalName(["CreateFileA", "CreateFileW", "NtCreateFile", "ZwCreateFile"]) and
  not call.getEnclosingFunction().hasGlobalName("wh_open_file") and
  not (
    call.getTarget().hasGlobalName(["CreateFileA", "CreateFileW"]) and
    call.getArgument(0).(StringLiteral).getValue() = "NUL"
  )
}

/** Only atomic new-file creation or non-truncating open-or-create is allowed. */
predicate preservingDisposition(Expr expr) {
  expr.getValue().toInt() = [2, 3]
  or
  exists(ConditionalExpr choice |
    expr = choice and
    preservingDisposition(choice.getThen()) and
    preservingDisposition(choice.getElse())
  )
}

predicate unsafeNativeDisposition(FunctionCall call) {
  call.getTarget().hasGlobalName(["NtCreateFile", "ZwCreateFile"]) and
  not preservingDisposition(call.getArgument(7))
}
