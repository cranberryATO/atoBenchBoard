import { useMutation } from "@tanstack/react-query"
import { toast } from "sonner"

import { acq, gen, SHAPES, type Acquisition as Acq, type Shape } from "@/cli"
import { NumberField } from "@/components/NumberField"
import { ScopeChart } from "@/components/ScopeChart"
import { Button } from "@/components/ui/button"
import {
  Card,
  CardContent,
  CardDescription,
  CardHeader,
  CardTitle,
} from "@/components/ui/card"
import { Label } from "@/components/ui/label"
import { useSessionState } from "@/lib/session-state"
import {
  Select,
  SelectContent,
  SelectItem,
  SelectTrigger,
  SelectValue,
} from "@/components/ui/select"

// Generator and acquisition are independent: the generator is started once
// and keeps running; each acquisition samples whatever is on the inputs.

function Generator() {
  // kept when leaving the page, and on a reload of the tab
  const [stored, setShape] = useSessionState<Shape>("scope.shape", "sine")
  // a shape saved by an older version may no longer exist
  const shape: Shape = SHAPES.includes(stored) ? stored : "sine"
  const [f, setF] = useSessionState("scope.f", 100)
  const [vpp, setVpp] = useSessionState("scope.vpp", 2000)

  const start = useMutation({
    mutationFn: () => gen(shape, f, vpp),
    onSuccess: (g) =>
      toast.success(`${g.shape} started, f = ${g.f} Hz, ${g.vpp} mVpp`),
    onError: (e: Error) => toast.error(e.message),
  })

  return (
    <Card>
      <CardHeader>
        <CardTitle>Generator</CardTitle>
        <CardDescription>
          Starts a waveform on <strong>DAC 1.1 (PA4)</strong>, centered on
          VREF/2. It keeps running until the next start.
        </CardDescription>
      </CardHeader>
      <CardContent>
        <div className="grid grid-cols-2 items-end gap-3 sm:grid-cols-4">
          <div className="flex flex-col gap-1.5">
            <Label>Shape</Label>
            <Select value={shape} onValueChange={(v) => setShape(v as Shape)}>
              <SelectTrigger>
                <SelectValue />
              </SelectTrigger>
              <SelectContent>
                {SHAPES.map((s) => (
                  <SelectItem key={s} value={s}>
                    {s}
                  </SelectItem>
                ))}
              </SelectContent>
            </Select>
          </div>
          <NumberField id="gen-f" label="f (Hz)" value={f} onChange={setF} />
          <NumberField
            id="gen-vpp"
            label="Vpp (mV)"
            value={vpp}
            onChange={setVpp}
          />
          <Button disabled={start.isPending} onClick={() => start.mutate()}>
            {start.isPending ? "Starting…" : "Start"}
          </Button>
        </div>
      </CardContent>
    </Card>
  )
}

function Acquisition() {
  // last acquisition: up to 2 x 4096 values, a few tens of KB
  const [data, setData] = useSessionState<Acq | null>("scope.data", null)

  const run = useMutation({
    mutationFn: acq,
    onSuccess: (d) => {
      setData(d)
      toast.success(`${d.n} points at ${d.fs} Hz`)
    },
    onError: (e: Error) => toast.error(e.message),
  })

  return (
    <Card>
      <CardHeader>
        <CardTitle>Acquisition</CardTitle>
        <CardDescription>
          <strong>ADC 1.1 (PA0)</strong> and <strong>1.5 (PB14)</strong> sample
          their input, at the rate of the generator. Connect ADC 1.1 to the
          input of the circuit and ADC 1.5 to its output.
        </CardDescription>
      </CardHeader>
      <CardContent className="flex flex-col gap-4">
        <div>
          <Button disabled={run.isPending} onClick={() => run.mutate()}>
            {run.isPending ? "Acquiring…" : "Acquire"}
          </Button>
        </div>
        {data ? (
          <ScopeChart data={data} />
        ) : (
          <p className="text-sm text-muted-foreground">No acquisition yet.</p>
        )}
      </CardContent>
    </Card>
  )
}

export function Scope() {
  return (
    <div className="flex flex-col gap-4">
      <Generator />
      <Acquisition />
    </div>
  )
}
