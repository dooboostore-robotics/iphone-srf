export type Imu = SrfViz.Messages[5];
export type Fix = SrfViz.Messages[22];
export type Image = SrfViz.Messages[17];

export type PhoneHost = {
  subscribe(name: 'diagnostics', callback: (message: SrfViz.Messages[10]) => void): () => void;
  subscribe(name: `${string}touch`, callback: (message: SrfViz.Messages[2]) => void): () => void;
  subscribe(name: string, callback: (image: Image) => void): () => void;
  callService(name: 'params/set', request: { node: string; parameters: Record<string, unknown> }): Promise<{ results?: SrfViz.ParameterResult[] }>;
} & Parameters<HTMLElementTagNameMap['srf-viz-topic-picker']['start']>[0];
