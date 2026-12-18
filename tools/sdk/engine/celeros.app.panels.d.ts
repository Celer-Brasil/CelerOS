declare namespace A {
    interface PanelBlock { s: string; role?: string; color?: number; }
    const panels: {
        version: string;
        split(area: LayoutRect, summaryH: number, actionH?: number): {
            wide: boolean; summary: LayoutRect; list: LayoutRect; action: LayoutRect;
        };
        scale(): { x: number; y: number };
        article(id: string, rect: LayoutRect, full: boolean, blocks: PanelBlock[]): void;
        detail(id: string, rect: LayoutRect, full: boolean, blocks: PanelBlock[]): boolean;
    };
}
