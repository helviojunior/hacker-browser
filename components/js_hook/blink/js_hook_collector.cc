// Ver js_hook_collector.h (#0009).
#include "third_party/blink/renderer/bindings/core/v8/js_hook_collector.h"

#include <utility>

#include "base/command_line.h"
#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/strings/pattern.h"
#include "base/strings/string_split.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "components/hacker_js_hook/common/js_hook_switches.h"
#include "components/hacker_js_hook/renderer/js_hook_encoder.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "third_party/blink/public/platform/browser_interface_broker_proxy.h"
#include "third_party/blink/public/platform/task_type.h"
#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/platform/weborigin/security_origin.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-debug.h"
#include "v8/include/v8-hackerbrowser.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-primitive.h"

namespace blink {

namespace {

// Config lida uma vez da linha de comando (empurrada pelo browser conforme as
// prefs de chrome://settings/hook).
bool g_config_loaded = false;
bool g_export_keys = false;
std::vector<std::string>* g_allow = nullptr;

void LoadConfig() {
  if (g_config_loaded) {
    return;
  }
  g_config_loaded = true;
  const base::CommandLine* cl = base::CommandLine::ForCurrentProcess();
  g_export_keys = cl->HasSwitch(hacker_js_hook::switches::kJsHookExportKeys);
  g_allow = new std::vector<std::string>();
  std::string patterns =
      cl->GetSwitchValueASCII(hacker_js_hook::switches::kJsHookAllow);
  for (const auto& p : base::SplitString(patterns, ",", base::TRIM_WHITESPACE,
                                         base::SPLIT_WANT_NONEMPTY)) {
    g_allow->push_back(p);
  }
}

bool HostAllowed(const std::string& host) {
  LoadConfig();
  if (g_allow->empty() || host.empty()) {
    return false;  // sem allowlist => não instrumenta nada (seguro).
  }
  for (const std::string& pat : *g_allow) {
    if (base::MatchPattern(host, pat)) {
      return true;
    }
  }
  return false;
}

std::string Utf8(v8::Isolate* isolate, v8::Local<v8::Value> v) {
  if (v.IsEmpty() || !v->IsString()) {
    return std::string();
  }
  v8::String::Utf8Value value(isolate, v);
  return *value ? std::string(*value, value.length()) : std::string();
}

void TraceCallback(v8::Isolate* isolate,
                   bool is_return,
                   v8::Local<v8::Value> value,
                   v8::Local<v8::Value>* argv,
                   int argc) {
  v8::HandleScope scope(isolate);
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  if (context.IsEmpty()) {
    return;
  }
  ExecutionContext* ec = ExecutionContext::From(context);
  if (!ec) {
    return;
  }
  const SecurityOrigin* origin = ec->GetSecurityOrigin();
  if (!origin || !HostAllowed(origin->Host().Utf8())) {
    return;
  }
  JsHookCollector::From(*ec)->Record(is_return, isolate, value, argv, argc);
}

}  // namespace

void InstallHackerBrowserJsHook() {
  v8::SetHackerBrowserTraceCallback(&TraceCallback);
}

// static
const char JsHookCollector::kSupplementName[] = "JsHookCollector";

// static
JsHookCollector* JsHookCollector::From(ExecutionContext& ec) {
  JsHookCollector* c = Supplement<ExecutionContext>::From<JsHookCollector>(&ec);
  if (!c) {
    c = MakeGarbageCollected<JsHookCollector>(ec);
    Supplement<ExecutionContext>::ProvideTo(ec, c);
  }
  return c;
}

JsHookCollector::JsHookCollector(ExecutionContext& context)
    : Supplement<ExecutionContext>(context),
      ExecutionContextLifecycleObserver(&context),
      remote_(&context) {
  const SecurityOrigin* origin = context.GetSecurityOrigin();
  host_ = origin ? origin->Host().Utf8() : std::string();
  if (context.IsServiceWorkerGlobalScope()) {
    context_type_ = "service";
  } else if (context.IsSharedWorkerGlobalScope()) {
    context_type_ = "shared";
  } else if (context.IsDedicatedWorkerGlobalScope()) {
    context_type_ = "dedicated";
  } else {
    context_type_ = "frame";
  }
}

void JsHookCollector::Record(bool is_return,
                             v8::Isolate* isolate,
                             v8::Local<v8::Value> value,
                             v8::Local<v8::Value>* argv,
                             int argc) {
  v8::Local<v8::Context> context = isolate->GetCurrentContext();
  if (context.IsEmpty()) {
    return;
  }
  EnsureRemote();  // liga o pipe durante a execução (nunca no teardown).

  std::string script_url, function_name;
  int function_line = 0;
  v8::Local<v8::StackTrace> trace = v8::StackTrace::CurrentStackTrace(
      isolate, 1, v8::StackTrace::kScriptId);
  if (!trace.IsEmpty() && trace->GetFrameCount() > 0) {
    v8::Local<v8::StackFrame> frame = trace->GetFrame(isolate, 0);
    script_url = Utf8(isolate, frame->GetScriptNameOrSourceURL());
    function_name = Utf8(isolate, frame->GetFunctionName());
    function_line = frame->GetLineNumber();
  }

  hacker_js_hook::EncodeOptions opts;
  opts.export_keys = g_export_keys;

  auto rec = hacker_js_hook::mojom::JsCallRecord::New();
  rec->ts_ms = (base::Time::Now() - base::Time::UnixEpoch()).InMilliseconds();
  rec->url_host = host_;
  rec->script_url = script_url;
  rec->function_name = function_name;
  rec->function_line = function_line;
  rec->stacktrace = std::string();  // TODO(#0009): stack completo em JSON.
  if (is_return) {
    rec->return_json =
        hacker_js_hook::EncodeValue(isolate, context, value, opts);
  } else {
    // SAFETY: o V8 passa argv com `argc` elementos válidos.
    auto args = UNSAFE_BUFFERS(
        base::span(argv, static_cast<size_t>(argc < 0 ? 0 : argc)));
    std::vector<v8::Local<v8::Value>> argvec(args.begin(), args.end());
    rec->args_json =
        hacker_js_hook::EncodeArgs(isolate, context, argvec, opts);
  }
  rec->context_type = context_type_;

  batch_.push_back(std::move(rec));
  if (batch_.size() >= 32) {
    Flush();
  }
}

void JsHookCollector::EnsureRemote() {
  if (remote_.is_bound()) {
    return;
  }
  ExecutionContext* ec = GetExecutionContext();
  if (!ec) {
    return;
  }
  ec->GetBrowserInterfaceBroker().GetInterface(
      remote_.BindNewPipeAndPassReceiver(
          ec->GetTaskRunner(TaskType::kMiscPlatformAPI)));
}

void JsHookCollector::Flush() {
  if (batch_.empty() || !remote_.is_bound()) {
    return;
  }
  remote_->Record(std::move(batch_));
  batch_.clear();
}

void JsHookCollector::ContextDestroyed() {
  Flush();
  remote_.reset();
}

void JsHookCollector::Trace(Visitor* visitor) const {
  visitor->Trace(remote_);
  Supplement<ExecutionContext>::Trace(visitor);
  ExecutionContextLifecycleObserver::Trace(visitor);
}

}  // namespace blink
