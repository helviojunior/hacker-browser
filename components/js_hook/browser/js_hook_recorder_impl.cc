// Ver js_hook_recorder_impl.h (#0009).
#include "components/hacker_js_hook/browser/js_hook_recorder_impl.h"

#include <utility>

#include "base/base_paths.h"
#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/path_service.h"
#include "base/task/thread_pool.h"
#include "components/hacker_js_hook/common/js_hook_switches.h"

namespace hacker_js_hook {

namespace {
// base::FilePath::CharType é wchar_t no Windows e char no POSIX; o literal
// precisa casar com ele (FILE_PATH_LITERAL), senão não há conversão no Win.
constexpr base::FilePath::CharType kDbFileName[] =
    FILE_PATH_LITERAL("hacker-js-hook.sqlite");
}  // namespace

// static
JsHookRecorderImpl* JsHookRecorderImpl::GetInstance() {
  static base::NoDestructor<JsHookRecorderImpl> instance;
  return instance.get();
}

JsHookRecorderImpl::JsHookRecorderImpl()
    : db_(base::ThreadPool::CreateSequencedTaskRunner(
              {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
               base::TaskShutdownBehavior::BLOCK_SHUTDOWN}),
          ResolveDbPath()) {}

JsHookRecorderImpl::~JsHookRecorderImpl() = default;

// static
base::FilePath JsHookRecorderImpl::ResolveDbPath() {
  const base::CommandLine* cmd = base::CommandLine::ForCurrentProcess();
  if (cmd->HasSwitch(switches::kJsHookDb)) {
    base::FilePath p = cmd->GetSwitchValuePath(switches::kJsHookDb);
    if (!p.empty()) {
      return p;
    }
  }
  base::FilePath home;
  if (!base::PathService::Get(base::DIR_HOME, &home) || home.empty()) {
    // Fallback improvável: diretório atual.
    return base::FilePath(kDbFileName);
  }
  return home.Append(kDbFileName);
}

void JsHookRecorderImpl::Bind(
    mojo::PendingReceiver<mojom::JsHookRecorder> receiver) {
  receivers_.Add(this, std::move(receiver));
}

void JsHookRecorderImpl::Record(std::vector<mojom::JsCallRecordPtr> batch) {
  db_.AsyncCall(&JsHookDatabase::InsertBatch).WithArgs(std::move(batch));
}

}  // namespace hacker_js_hook
