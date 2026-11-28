#ifndef GUAYABA_SCENE_SCENEMANAGER_HPP
#define GUAYABA_SCENE_SCENEMANAGER_HPP

#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

#include <guayaba/Core/InputEvent.hpp>
#include <guayaba/Core/NodeRef.hpp>
#include <guayaba/Core/Vec2.hpp>
#include <guayaba/Terminal/IOSTerminal.hpp>

namespace guayaba {

class ConsoleRenderer;
class Node;

/*
    Owns the active scene root and runs the frame loop.

    change_scene() takes a unique_ptr, so the hand-off of a root is visible in the
    type rather than being a matter of discipline. take_scene() gives the root
    back if you would rather keep it alive across a scene change.
*/
class SceneManager {
    private:
        std::unique_ptr<Node> root_node;

        bool is_running = false;
        SceneManager() = default;
        SceneManager(const SceneManager&) = delete;
        SceneManager& operator=(const SceneManager&) = delete;

        // Stamped at construction so a run_frame() driven by tests, without
        // start_running(), does not report a delta measured from the epoch.
        std::chrono::high_resolution_clock::time_point m_lastTime =
            std::chrono::high_resolution_clock::now();
        double m_deltaTime = 0.0;

        unsigned long int frame_count = 0;

        // Frame rate cap. 0 means uncapped: the loop runs as fast as it can.
        int target_fps = 0;

        std::unique_ptr<Node> next_scene;

        std::unique_ptr<IOSTerminal> os_terminal;

        // Calls waiting for the next frame. The mutex makes call_deferred() safe
        // from any thread; the queue itself is only touched by the frame thread
        // while holding it.
        std::mutex deferred_mutex;
        std::vector<std::function<void()>> deferred_calls;

        // Applies a pending change_scene(), if any. Separated from run_frame() so
        // start_running() can apply it before polling the terminal, which is the
        // order the loop has always used.
        void apply_pending_scene();

        // Runs and empties the queue. Called by run_frame() before layout, so a
        // deferred change is visible to this frame. Private on purpose: tests
        // exercise it through run_frame().
        void drain_deferred_calls();

    public:
        static SceneManager& get_instance();

        void process_scene();

        /*
            Queues `call` to run at the start of the next frame, before layout.
            Safe from any thread, including one that is not the frame thread. An
            empty std::function is ignored.

            A call queued from inside a deferred call runs on the following frame,
            not in the same drain. If a call throws, the ones after it are put back
            at the front of the queue and the exception propagates.

            Deferred calls survive a scene change. Capture what you need by id or
            with a NodeRef, never as a raw node pointer.
        */
        void call_deferred(std::function<void()> call);

        /*
            Runs one frame against a renderer and a set of events the caller owns.

            This is the body of the loop, minus the terminal: it applies a pending
            scene change, clears the buffer, lays out, routes the events, updates,
            draws, drains queued deletions and presents. The terminal-specific
            parts - polling input, resizing the buffer against the physical screen,
            and the frame-rate sleep - stay in start_running().

            Public so tests can drive frames headlessly with synthesized events.
            When there is no scene after applying the change, the call does
            nothing: no layout, no present, no frame_count.
        */
        void run_frame(ConsoleRenderer& renderer, std::vector<InputEvent> events);

// Non-owning. Empty once the scene is gone - including when the scene is
    // swapped out from under a handle you were holding.
    NodeRef<Node> get_current_scene();

        // The manager takes ownership.
        void change_scene(std::unique_ptr<Node> new_root);

        // Hands the current root back to the caller, who becomes responsible for
        // destroying it. The scene becomes null until the next change_scene().
        std::unique_ptr<Node> take_scene();

        void start_running();

        void stop_running();

        /*
            Temporarily gives the terminal back to the caller, for running an
            external editor or pager, and takes it again afterwards. The frame
            loop must be the caller: these are meant to be used from a script
            callback, which blocks the loop while the child runs.

            No-op when the manager is not running.
        */
        void suspend_terminal();
        void resume_terminal();

        /*
            Frame rate cap for the loop. 0 (the default) leaves it uncapped, for a
            scene that measures its own frame time. A positive value makes the loop
            sleep out the unused part of each frame's budget, so a scene that only
            changes on an interval does not burn a core redrawing unchanged frames.

            Set before start_running() (or any time from a running scene). Safe
            to change between frames; the new value is read on the next one.
        */
        void set_target_fps(int fps);
        int get_target_fps() const;

        unsigned long int get_frame_count() const;

        void increase_frame_count();
};

} // namespace guayaba

#endif // GUAYABA_SCENE_SCENEMANAGER_HPP