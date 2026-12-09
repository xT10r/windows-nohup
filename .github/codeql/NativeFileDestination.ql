/**
 * @name Externally controlled native file destination
 * @description A native file destination derived from external input requires
 *              authorization in its calling context, even when link traversal
 *              and destructive replacement are prevented.
 * @kind path-problem
 * @problem.severity warning
 * @security-severity 7.5
 * @precision medium
 * @id cpp/winnohup-native-file-destination
 * @tags security
 *       external/cwe/cwe-073
 */

import cpp
import semmle.code.cpp.security.FlowSources
import semmle.code.cpp.ir.IR
import semmle.code.cpp.ir.dataflow.TaintTracking

// The standard cpp/path-injection query recognizes CreateFile* but does not
// model NtCreateFile. Keep visibility at our application-level boundary;
// local path checks and OBJ_DONT_REPARSE are not authorization sanitizers.
module NativeDestinationConfig implements DataFlow::ConfigSig {
  predicate isSource(DataFlow::Node node) { node instanceof FlowSource }

  predicate isSink(DataFlow::Node node) {
    exists(FunctionCall call |
      call.getTarget().hasGlobalName("wh_open_file") and
      node.asIndirectArgument() = call.getArgument(0)
    )
  }
}

module NativeDestinations = TaintTracking::Global<NativeDestinationConfig>;

import NativeDestinations::PathGraph

from NativeDestinations::PathNode source, NativeDestinations::PathNode sink
where NativeDestinations::flowPath(source, sink)
select sink.getNode(), source, sink,
  "This native file destination originates from $@. Review the caller's authority and directory ownership before accepting this flow.",
  source.getNode(), "external input"
