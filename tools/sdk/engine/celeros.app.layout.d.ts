declare namespace A {
    interface LayoutRect { x: number; y: number; w: number; h: number; }
    const layout: {
        version: string;
        /** Largura virtual equivalente a uma altura no painel. */
        widthForHeight(height: number): number;
        /** Centraliza sem ultrapassar o limite físico de leitura. */
        constrain(rect: LayoutRect, maxWidthPx: number): LayoutRect;
        /** Área útil com a margem do gesto quando habilitada em A.init. top e bottom reservam faixas, pad vale 4 por padrão. */
        bounds(o?: { top?: number; bottom?: number; pad?: number }): LayoutRect;
        /** Quantas colunas cabem com a largura física solicitada (mínimo 1). */
        columns(rect: LayoutRect, minWidthPx: number, gap?: number): number;
        /** Célula em coordenadas virtuais, índice por linha a partir de zero. */
        cell(rect: LayoutRect, cols: number, rows: number, index: number, gap?: number): LayoutRect;
    };
}
