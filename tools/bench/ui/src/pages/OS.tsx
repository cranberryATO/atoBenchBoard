import { useQuery } from "@tanstack/react-query"
import { cn } from "cn"

import { ps, type Task, type TaskState } from "@/cli"
import {
  Card,
  CardContent,
  CardDescription,
  CardHeader,
  CardTitle,
} from "@/components/ui/card"

const POLL_MS = 2000
const WORD_BYTES = 4 // StackType_t on the Cortex-M4

// below these, the free stack is worth a look (bytes)
const STACK_DANGER = 128
const STACK_WARNING = 256

const STATES: Record<TaskState, { label: string; className: string }> = {
  X: { label: "running", className: "bg-primary text-primary-foreground" },
  R: { label: "ready", className: "bg-chart-2 text-background" },
  B: { label: "blocked", className: "bg-muted text-foreground" },
  // also a task blocked without timeout (portMAX_DELAY)
  S: { label: "suspended", className: "bg-muted text-muted-foreground" },
  D: { label: "deleted", className: "bg-destructive text-background" },
  "?": { label: "invalid", className: "bg-destructive text-background" },
}

function StateBadge({ state }: { state: TaskState }) {
  const s = STATES[state] ?? STATES["?"]
  return (
    <span
      className={cn(
        "inline-block w-20 px-1.5 py-0.5 text-center text-xs font-medium",
        s.className
      )}
    >
      {s.label}
    </span>
  )
}

function stackColor(bytes: number) {
  if (bytes < STACK_DANGER) return "bg-destructive"
  if (bytes < STACK_WARNING) return "bg-amber-500"
  return "bg-chart-2"
}

/** Free stack: a bar relative to the largest of the tasks, and the bytes. */
function StackBar({ bytes, max }: { bytes: number; max: number }) {
  const percent = max > 0 ? (100 * bytes) / max : 0
  return (
    <div className="flex items-center gap-3">
      <div className="h-3 flex-1 bg-muted">
        <div
          className={cn("h-full", stackColor(bytes))}
          style={{ width: `${percent}%` }}
        />
      </div>
      <span
        className={cn(
          "w-16 text-right text-sm tabular-nums",
          bytes < STACK_DANGER && "font-semibold text-destructive"
        )}
      >
        {bytes} B
      </span>
    </div>
  )
}

function TaskRow({ task, maxBytes }: { task: Task; maxBytes: number }) {
  return (
    <div className="grid grid-cols-[minmax(7rem,10rem)_5rem_3rem_1fr] items-center gap-4 py-1.5">
      <span className="truncate font-mono text-sm" title={task.name}>
        {task.name}
      </span>
      <StateBadge state={task.state} />
      <span className="text-right text-sm tabular-nums">{task.prio}</span>
      <StackBar bytes={task.stack * WORD_BYTES} max={maxBytes} />
    </div>
  )
}

function Tasks() {
  const query = useQuery({
    queryKey: ["ps"],
    queryFn: ps,
    refetchInterval: POLL_MS,
  })

  if (query.isPending) {
    return <p className="text-sm text-muted-foreground">Loading…</p>
  }
  if (query.isError) {
    return <p className="text-sm text-destructive">{query.error.message}</p>
  }

  // highest priority first, then in creation order
  const tasks = [...query.data.tasks].sort(
    (a, b) => b.prio - a.prio || a.num - b.num
  )
  const maxBytes = Math.max(...tasks.map((t) => t.stack * WORD_BYTES))

  return (
    <div className="flex flex-col">
      <div className="grid grid-cols-[minmax(7rem,10rem)_5rem_3rem_1fr] gap-4 border-b pb-1.5 text-xs text-muted-foreground">
        <span>Task</span>
        <span>State</span>
        <span className="text-right">Prio</span>
        <span>Minimum free stack</span>
      </div>
      {tasks.map((t) => (
        <TaskRow key={t.num} task={t} maxBytes={maxBytes} />
      ))}
    </div>
  )
}

export function OS() {
  return (
    <Card>
      <CardHeader>
        <CardTitle>FreeRTOS tasks</CardTitle>
        <CardDescription>
          Refreshed every {POLL_MS / 1000} s. The free stack is the lowest ever
          reached (high water mark): below {STACK_WARNING} B it is worth a look,
          below {STACK_DANGER} B the task is close to an overflow. A task
          waiting without timeout shows as suspended.
        </CardDescription>
      </CardHeader>
      <CardContent>
        <Tasks />
      </CardContent>
    </Card>
  )
}
