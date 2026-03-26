import { useEffect, useMemo, useRef, useState } from "react";
import uPlot from "uplot";
import "uplot/dist/uPlot.min.css";
import type { StatsResponse } from "./api/types";

const API_BASE = import.meta.env.DEV ? "" : "";

async function fetchStats(): Promise<StatsResponse | null> {
  const r = await fetch(`${API_BASE}/api/stats`);
  if (!r.ok) return null;
  return r.json() as Promise<StatsResponse>;
}

export default function App() {
  const [stats, setStats] = useState<StatsResponse | null>(null);
  const [wsState, setWsState] = useState<string>("off");
  const chartRef = useRef<HTMLDivElement>(null);
  const uRef = useRef<uPlot | null>(null);

  const series = useMemo(() => {
    const pts = stats?.rate_bps_series ?? [];
    const xs: number[] = [];
    const ys: number[] = [];
    for (const [t, bps] of pts) {
      xs.push(t);
      ys.push(bps / 1e6);
    }
    return { xs, ys };
  }, [stats]);

  useEffect(() => {
    fetchStats().then(setStats);
  }, []);

  useEffect(() => {
    const proto = window.location.protocol === "https:" ? "wss:" : "ws:";
    const host = import.meta.env.DEV ? "127.0.0.1:8081" : window.location.host;
    const url = `${proto}//${host}/`;
    let ws: WebSocket | null = null;
    try {
      ws = new WebSocket(url);
      ws.onopen = () => setWsState("open");
      ws.onclose = () => setWsState("closed");
      ws.onerror = () => setWsState("error");
      ws.onmessage = (ev) => {
        try {
          const j = JSON.parse(ev.data as string) as StatsResponse;
          if (j.ok) setStats(j);
        } catch {
          /* ignore */
        }
      };
    } catch {
      setWsState("error");
    }
    return () => {
      ws?.close();
    };
  }, []);

  useEffect(() => {
    const el = chartRef.current;
    if (!el) return;
    uRef.current?.destroy();
    const data: uPlot.AlignedData = [series.xs, series.ys];
    uRef.current = new uPlot(
      {
        width: Math.min(900, el.clientWidth || 600),
        height: 220,
        scales: { x: { time: true } },
        series: [{}, { label: "Mb/s", stroke: "#8ab4f8", width: 2 }],
        axes: [{ stroke: "#9aa0a6" }, { stroke: "#9aa0a6" }],
      },
      data,
      el,
    );
    return () => {
      uRef.current?.destroy();
      uRef.current = null;
    };
  }, [series]);

  const topProtos = useMemo(() => {
    const e = stats?.by_proto ?? {};
    return Object.entries(e)
      .sort((a, b) => b[1] - a[1])
      .slice(0, 12);
  }, [stats]);

  return (
    <div style={{ padding: "1.25rem", maxWidth: 960, margin: "0 auto" }}>
      <header style={{ marginBottom: "1rem" }}>
        <h1 style={{ margin: 0, fontSize: "1.5rem" }}>NetPulse</h1>
        <p style={{ margin: "0.35rem 0 0", color: "#9aa0a6", fontSize: "0.9rem" }}>
          实时指标（WebSocket: {wsState}）· 开发模式下请同时运行{" "}
          <code style={{ color: "#bdc1c6" }}>netpulse-desktop</code> 与{" "}
          <code style={{ color: "#bdc1c6" }}>npm run dev</code>
        </p>
      </header>

      <section
        style={{
          display: "grid",
          gridTemplateColumns: "repeat(auto-fit, minmax(140px, 1fr))",
          gap: "0.75rem",
          marginBottom: "1.25rem",
        }}
      >
        <Stat label="Packets" value={stats?.packets?.toLocaleString() ?? "—"} />
        <Stat label="Bytes" value={stats?.bytes != null ? formatBytes(stats.bytes) : "—"} />
        <Stat label="Flows" value={stats?.flows_active?.toLocaleString() ?? "—"} />
        <Stat label="nDPI" value={stats?.ndpi_enabled ? "on" : "off"} />
      </section>

      <section style={{ marginBottom: "1.25rem" }}>
        <h2 style={{ fontSize: "1rem", margin: "0 0 0.5rem" }}>速率（估计，1s 推送）</h2>
        <div ref={chartRef} />
      </section>

      <section>
        <h2 style={{ fontSize: "1rem", margin: "0 0 0.5rem" }}>按协议（包计数）</h2>
        <ul style={{ listStyle: "none", padding: 0, margin: 0 }}>
          {topProtos.map(([k, v]) => (
            <li
              key={k}
              style={{
                display: "flex",
                justifyContent: "space-between",
                padding: "0.35rem 0",
                borderBottom: "1px solid #30363d",
              }}
            >
              <span>{k}</span>
              <span style={{ color: "#9aa0a6" }}>{v.toLocaleString()}</span>
            </li>
          ))}
        </ul>
      </section>
    </div>
  );
}

function Stat({ label, value }: { label: string; value: string }) {
  return (
    <div style={{ background: "#1a2332", borderRadius: 8, padding: "0.75rem 1rem" }}>
      <div style={{ color: "#9aa0a6", fontSize: "0.75rem" }}>{label}</div>
      <div style={{ fontSize: "1.1rem", fontWeight: 600 }}>{value}</div>
    </div>
  );
}

function formatBytes(n: number): string {
  if (n < 1024) return `${n} B`;
  if (n < 1024 * 1024) return `${(n / 1024).toFixed(1)} KiB`;
  if (n < 1024 * 1024 * 1024) return `${(n / (1024 * 1024)).toFixed(2)} MiB`;
  return `${(n / (1024 * 1024 * 1024)).toFixed(2)} GiB`;
}
