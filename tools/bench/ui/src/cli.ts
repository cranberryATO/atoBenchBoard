// Access to the board: CLI command lines sent through the relay
// (POST /api/cli, tools/bench/server). The only module that knows the CLI
// syntax; the reply types mirror the json mode of the firmware.

/** Reply of the board with "ok" not true. */
export class CliError extends Error {
  readonly line: string
  readonly reply: Record<string, unknown>
  constructor(line: string, reply: Record<string, unknown>) {
    super(`${line}: ${String(reply.error ?? "invalid reply")}`)
    this.line = line
    this.reply = reply
  }
}

/** The relay could not get a reply (port absent, no answer...). */
export class RelayError extends Error {
  readonly status: number
  constructor(status: number, detail: string) {
    super(`relay ${status}: ${detail}`)
    this.status = status
  }
}

export type Reply = { ok: boolean; error?: string; [key: string]: unknown }

type Options = { replyBytes?: number; timeout?: number }

/** Send a line, return the reply as is, ok or not (console). */
export async function cliRaw(line: string, opts: Options = {}): Promise<Reply> {
  const res = await fetch("/api/cli", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({
      line,
      reply_bytes: opts.replyBytes ?? 0,
      timeout: opts.timeout ?? null,
    }),
  })
  const body = await res.json().catch(() => ({}))
  if (!res.ok) {
    const detail = body.detail
    throw new RelayError(
      res.status,
      typeof detail === "string" ? detail : res.statusText
    )
  }
  return body as Reply
}

/** Send a line, return the reply; throws CliError if it is not ok. */
export async function cli<T>(line: string, opts: Options = {}): Promise<T> {
  const reply = await cliRaw(line, opts)
  if (reply.ok !== true) {
    throw new CliError(line, reply)
  }
  return reply as T
}

// GPIO --------------------------------------------------------------------

export type PinMode = "IN" | "OUT" | "AF" | "ANL"

export type GpioPin = {
  pin: number
  mode: PinMode
  pull: string
  level: number
  af: string // "-" when not in AF mode
}

export type GpioPort = { port: string; clock: boolean; pins: GpioPin[] }

export type GpioShow = { ports: GpioPort[] }

export const gpioShow = () => cli<GpioShow>("gpio show")

/** Pins by name ("PA5"); the pins of ports without clock are absent. */
export function pinsByName(show: GpioShow): Map<string, GpioPin> {
  const pins = new Map<string, GpioPin>()
  for (const port of show.ports) {
    for (const pin of port.pins) {
      pins.set(`P${port.port.at(-1)}${pin.pin}`, pin)
    }
  }
  return pins
}

/** Only on a pin configured as output. */
export const gpioSet = (pin: string, level: 0 | 1) =>
  cli<{ pin: string; level: number }>(`gpio set ${pin} ${level}`)

// OS ----------------------------------------------------------------------

/**
 * State of a task, as uxTaskGetSystemState() reports it: X running,
 * R ready, B blocked (with a timeout), S suspended (or blocked without
 * timeout), D deleted, ? invalid.
 */
export type TaskState = "X" | "R" | "B" | "S" | "D" | "?"

export type Task = {
  name: string
  state: TaskState
  prio: number
  stack: number // high water mark: minimum free stack ever, in words
  num: number // creation order
}

/** The FreeRTOS tasks. */
export const ps = () => cli<{ tasks: Task[] }>("ps")

// Analog ------------------------------------------------------------------

export type AdcInfo = {
  adc: number
  trigger: "software" | "timer"
  channels: number[] // regular sequence configured in CubeMX
}

/** The ADCs configured in CubeMX, and their channels. */
export const adcList = () => cli<{ adcs: AdcInfo[] }>("adc list")

/**
 * Single conversion of a software-triggered ADC: the channel of rank 1 of
 * the regular sequence configured in CubeMX (the firmware does not
 * reprogram the sequence).
 */
export const adcRead = (n: number) =>
  cli<{ raw: number; mv: number }>(`adc read ${n}`)

export type DacOutput = {
  dac: number
  ch: number
  enabled: boolean // started (HAL_DAC_Start)
  raw: number
  mv: number
}

/** The channels of the DACs, enabled or not, and their current output. */
export const dacList = () => cli<{ outputs: DacOutput[] }>("dac list")

export const dac = (n: number, ch: number, mv: number) =>
  cli<{ raw: number; mv: number }>(`dac set ${n} ${ch} ${mv}`)

// Generator and acquisition: two independent commands. "dac gen" starts the
// generator on DAC1 OUT1, which keeps running; "dac acq" samples the inputs,
// whatever the generator does.

export const SHAPES = ["sine", "square", "saw"] as const
export type Shape = (typeof SHAPES)[number]

export type Gen = { shape: Shape; f: number; vpp: number }

export const gen = (shape: Shape, f: number, vpp: number) =>
  cli<Gen>(`dac gen ${shape} ${f} ${vpp}`)

/** An acquisition: sample rate and number of points set by the firmware. */
export type Acquisition = {
  fs: number // Hz
  n: number // points per channel
  vref: number // mV
  full: number // full scale, raw
  in_label: string
  out_label: string
  in: number[] // raw
  out: number[]
}

// Upper bound of the number of points, only to size the reply timeout: the
// relay returns as soon as the reply line is complete.
const MAX_POINTS = 4096

/** Acquire, and return the points ("dac acq" replies with them). */
export const acq = () =>
  // up to "4095," per value, 2 values per point
  cli<Acquisition>("dac acq", { replyBytes: 10 * MAX_POINTS + 300 })

/** The last acquisition again. */
export const dump = () =>
  cli<Acquisition>("dump", { replyBytes: 10 * MAX_POINTS + 300 })
