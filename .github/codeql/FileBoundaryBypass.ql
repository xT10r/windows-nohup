/**
 * @name File destination bypasses the hardened opener
 * @description Direct native filesystem opens bypass the local-file and no-reparse policy.
 * @kind problem
 * @problem.severity error
 * @security-severity 7.5
 * @precision high
 * @id cpp/winnohup-file-boundary-bypass
 * @tags security
 *       external/cwe/cwe-073
 */
import cpp
import FileBoundary

from FunctionCall call
where fileBoundaryBypass(call)
select call, "Open file destinations through wh_open_file; only literal NUL handles may bypass its policy."
