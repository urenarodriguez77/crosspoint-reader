// ActivityManager with only the screens the deck has: Moss is home, and there are no books, plugins
// or file transfer. Screen changes, results and rendering follow src/activities/ActivityManager.cpp;
// keep the two in step.

#include <Memory.h>

#include <algorithm>

#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
#include "activities/planner/MossPlannerActivity.h"
#include "components/HeaderBackTapTarget.h"

static portMUX_TYPE spinlock = portMUX_INITIALIZER_UNLOCKED;

ActivityManager::ActivityManager(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : renderer(renderer), mappedInput(mappedInput), renderingMutex(xSemaphoreCreateMutex()) {
  assert(renderingMutex != nullptr && "Failed to create rendering mutex");
  stackActivities.reserve(10);
}

ActivityManager::~ActivityManager() { assert(false); /* should never be called */ }

void ActivityManager::begin() {
  constexpr uint32_t STACK_BYTES = 16384;
  xTaskCreatePinnedToCore(&renderTaskTrampoline, "Render", STACK_BYTES, this, 1, &renderTaskHandle, 1);
  assert(renderTaskHandle != nullptr && "Failed to create render task");
}

void ActivityManager::renderTaskTrampoline(void* param) { static_cast<ActivityManager*>(param)->renderTaskLoop(); }

void ActivityManager::renderTaskLoop() {
  while (true) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    {
      RenderLock lock;
      if (currentActivity) {
        const uint32_t renderingVisit = screenVisit;
        currentActivity->render(std::move(lock));
        paintedVisit.store(renderingVisit, std::memory_order_release);
      }
    }
    taskENTER_CRITICAL(&spinlock);
    const TaskHandle_t waiter = waitingTaskHandle;
    waitingTaskHandle = nullptr;
    taskEXIT_CRITICAL(&spinlock);
    if (waiter) xTaskNotify(waiter, 1, eIncrement);
  }
}

void ActivityManager::loop() {
  if (mappedInput.consumeSuppressedRelease()) return;
  if (currentActivity) currentActivity->loop();

  while (pendingAction != PendingAction::None) {
    if (pendingAction == PendingAction::Pop) {
      RenderLock lock;
      pendingAction = PendingAction::None;
      if (!currentActivity) continue;
      ++screenVisit;
      ActivityResult popped = std::move(currentActivity->result);
      exitActivity(lock);
      if (stackActivities.empty()) {
        lock.unlock();  // goHome may acquire its own lock
        goHome();
        continue;
      }
      currentActivity = std::move(stackActivities.back());
      stackActivities.pop_back();
      if (currentActivity->resultHandler) {
        // Moved out first: the handler may start another activity for a result.
        auto handler = std::move(currentActivity->resultHandler);
        currentActivity->resultHandler = nullptr;
        lock.unlock();  // the handler may acquire its own lock
        handler(popped);
      }
      if (pendingAction == PendingAction::None) requestUpdate();
      continue;
    }

    if (!pendingActivity) {
      pendingAction = PendingAction::None;
      break;
    }
    RenderLock lock;
    if (pendingAction == PendingAction::Push) {
      stackActivities.push_back(std::move(currentActivity));
      HeaderBackTapTarget::clear();
    } else {
      exitActivity(lock);
      while (!stackActivities.empty()) {
        stackActivities.back()->onExit();
        stackActivities.pop_back();
      }
    }
    ++screenVisit;
    pendingAction = PendingAction::None;
    currentActivity = std::move(pendingActivity);
    lock.unlock();  // onEnter may acquire its own lock
    currentActivity->onEnter();
  }

  if (requestedUpdate.exchange(false) && renderTaskHandle) xTaskNotify(renderTaskHandle, 1, eIncrement);
}

void ActivityManager::exitActivity(const RenderLock&) {
  if (currentActivity) {
    currentActivity->onExit();
    currentActivity.reset();
  }
  HeaderBackTapTarget::clear();
}

void ActivityManager::replaceActivity(std::unique_ptr<Activity>&& newActivity) {
  if (currentActivity) {
    // Later, in loop(): the current activity may be the caller.
    pendingActivity = std::move(newActivity);
    pendingAction = PendingAction::Replace;
  } else {
    currentActivity = std::move(newActivity);
    currentActivity->onEnter();
  }
}

void ActivityManager::goHome(HomeMenuItem, bool) {
  // The planner is always the first screen, so with nothing under the current one this is it.
  if (currentActivity && stackActivities.empty()) return;
  goToPlanner();
}

void ActivityManager::goToPlanner() {
  auto activity = makeUniqueNoThrow<MossPlannerActivity>(renderer, mappedInput);
  if (!activity) {
    LOG_ERR("ACT", "OOM: planner activity");
    return;
  }
  replaceActivity(std::move(activity));
}

void ActivityManager::goToReader(std::string, bool) {}

void ActivityManager::pushActivity(std::unique_ptr<Activity>&& activity) {
  if (pendingActivity) LOG_ERR("ACT", "pendingActivity while pushActivity is not expected");
  pendingActivity = std::move(activity);
  pendingAction = PendingAction::Push;
}

void ActivityManager::popActivity() {
  if (pendingActivity) {
    LOG_ERR("ACT", "pendingActivity while popActivity is not expected");
    pendingActivity.reset();
  }
  pendingAction = PendingAction::Pop;
}

bool ActivityManager::preventAutoSleep() const {
  return hasUnsavedText() || (currentActivity && currentActivity->preventAutoSleep());
}

bool ActivityManager::hasUnsavedText() const {
  if (currentActivity && currentActivity->hasUnsavedText()) return true;
  return std::any_of(stackActivities.begin(), stackActivities.end(),
                     [](const auto& activity) { return activity->hasUnsavedText(); });
}

bool ActivityManager::isForegroundTextEntry() const {
  return currentActivity && currentActivity->takesBluetoothTyping();
}

void ActivityManager::prepareForSleep() {
  RenderLock lock;
  for (const auto& activity : stackActivities) activity->prepareForSleep();
  if (currentActivity) currentActivity->prepareForSleep();
}

// Closes every screen, so each saves what it keeps until it is left. The caller draws the sleep screen.
void ActivityManager::goToSleep(bool) {
  RenderLock lock;
  exitActivity(lock);
  while (!stackActivities.empty()) {
    stackActivities.back()->onExit();
    stackActivities.pop_back();
  }
}

void ActivityManager::requestUpdate(const bool immediate) {
  if (!immediate) {
    requestedUpdate.store(true);
  } else if (renderTaskHandle) {
    xTaskNotify(renderTaskHandle, 1, eIncrement);
  }
}

void ActivityManager::requestUpdateAndWait() {
  if (!renderTaskHandle) return;
  assert(xTaskGetCurrentTaskHandle() != renderTaskHandle && "The render task cannot wait for itself");
  assert(xSemaphoreGetMutexHolder(renderingMutex) != xTaskGetCurrentTaskHandle() && "Waiting with the render lock");
  taskENTER_CRITICAL(&spinlock);
  waitingTaskHandle = xTaskGetCurrentTaskHandle();
  taskEXIT_CRITICAL(&spinlock);
  xTaskNotify(renderTaskHandle, 1, eIncrement);
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
}

// --- RenderLock ----------------------------------------------------------------

RenderLock::RenderLock(const Mode mode) {
  isLocked = xSemaphoreTake(activityManager.renderingMutex, mode == Mode::Try ? 0 : portMAX_DELAY) == pdTRUE;
}
RenderLock::RenderLock(Activity&) : RenderLock(Mode::Blocking) {}
RenderLock::~RenderLock() { unlock(); }
void RenderLock::unlock() {
  if (!isLocked) return;
  isLocked = false;
  xSemaphoreGive(activityManager.renderingMutex);
}
bool RenderLock::peek() { return xQueuePeek(activityManager.renderingMutex, nullptr, 0) != pdTRUE; }
