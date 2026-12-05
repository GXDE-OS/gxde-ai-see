// Both bundlers must resolve assets and Markdown extensions the same way.
export const sharedConfig = {
  // Relative paths allow the Qt host to load the assets from qrc:// or file://.
  base: './',
  resolve: {
    // LLMs also write TeX as \(…\) and \[…\].
    alias: { 'micromark-extension-math': 'micromark-extension-llm-math' },
  },
}
