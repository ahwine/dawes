import { spawn } from "node:child_process"
import os from "node:os"
import path from "node:path"
import { Plugin } from "@opencode/plugin"

type AnyEvent = {
  id?: string
  type?: string
  location?: { directory?: string }
  data?: {
    sessionID?: string
    error?: { type?: string; message?: string }
  }
}

const NOTIFIER = path.join(os.homedir(), ".local", "bin", "agent-turn-notify")

function dispatchNotify(payload: Record<string, unknown>) {
  try {
    const child = spawn(NOTIFIER, ["opencode", JSON.stringify(payload)], {
      detached: true,
      stdio: "ignore",
    })
    child.unref()
  } catch {
    // Never interrupt OpenCode server execution if desktop notification fails.
  }
}

export default Plugin.define({
  id: "opencode.notify",
  async setup(ctx) {
    const controller = new AbortController()

    void (async () => {
      try {
        for await (const raw of ctx.event.subscribe({
          types: ["session.execution.succeeded", "session.execution.failed"],
          signal: controller.signal,
        })) {
          const event = raw as AnyEvent
          const sessionID = event.data?.sessionID
          if (!sessionID) continue

          const isError = event.type === "session.execution.failed"
          if (isError && event.data?.error?.type === "provider.free-limit") {
            continue
          }

          dispatchNotify({
            eventId: event.id ?? "",
            type: event.type ?? "",
            sessionID,
            cwd: event.location?.directory ?? "",
            isError,
            errorMessage: event.data?.error?.message ?? "",
          })
        }
      } catch {
        // Subscription aborted on plugin unload.
      }
    })()

    return () => {
      controller.abort()
    }
  },
})
