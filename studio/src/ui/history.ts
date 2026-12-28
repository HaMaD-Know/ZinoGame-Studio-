/** While a script is open, undo belongs to its editor. */
export const fileHistory: { undo?: () => void; redo?: () => void } = {}
