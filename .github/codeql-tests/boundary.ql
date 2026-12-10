import cpp
import FileBoundary

from FunctionCall call, string reason
where
  fileBoundaryBypass(call) and reason = "bypass"
  or
  unsafeNativeDisposition(call) and reason = "disposition"
select call.getEnclosingFunction().getName(), reason
