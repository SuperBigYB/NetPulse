/** Mirrors `Engine::stats_json()` */
export interface StatsResponse {
  ok: boolean;
  ndpi_enabled: boolean;
  packets: number;
  bytes: number;
  flows_active: number;
  by_proto: Record<string, number>;
  /** [unix_seconds, bits_per_second] */
  rate_bps_series: [number, number][];
}
