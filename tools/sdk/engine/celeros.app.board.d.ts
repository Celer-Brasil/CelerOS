declare namespace A {
    interface BoardArea {
        side: boolean;
        area: LayoutRect;
        field: LayoutRect;
        hud: LayoutRect;
        first: LayoutRect;
        second: LayoutRect;
        gfx: Pick<typeof System, "mixColor" | "setTextColor" | "setTextDatum" | "fillRect" |
            "drawRect" | "fillRoundRect" | "drawRoundRect" | "fillSmoothRoundRect" |
            "fillGradient" | "fillSmoothCircle" | "drawCircle" | "drawWideLine" | "fillTriangle"> & {
                drawString(s: string, x: number, y: number, font: number, maxWidth?: number): void;
            };
        localX(x: number): number;
        localY(y: number): number;
        contains(x: number, y: number): boolean;
        paint(sig: string | number, draw: () => void): boolean;
    }
    const board: {
        version: string;
        dialog(a: LayoutRect, full: boolean, title: string, detail: string, color: number,
               mode: 'pause' | 'win' | 'end'): string | null;
        cover(v: BoardArea, full: boolean, name: string, hint: string, stats: string, height: number,
              art?: (cx: number, cy: number, height: number) => void): LayoutRect;
        hud(v: BoardArea, full: boolean, title: string, detail: string, value: string, color?: number): void;
        fit(source: LayoutRect, buttons?: boolean): BoardArea;
    };
}
