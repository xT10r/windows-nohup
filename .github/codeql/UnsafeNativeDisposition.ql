/**
 * @name Native file open may replace existing contents
 * @description A native file open uses a destructive or unproven creation disposition.
 * @kind problem
 * @problem.severity error
 * @security-severity 7.5
 * @precision high
 * @id cpp/winnohup-unsafe-native-disposition
 * @tags security
 *       external/cwe/cwe-073
 */
import cpp
import FileBoundary

from FunctionCall call
where unsafeNativeDisposition(call)
select call, "Use FILE_CREATE or FILE_OPEN_IF; other dispositions can replace or truncate a destination before validation."
