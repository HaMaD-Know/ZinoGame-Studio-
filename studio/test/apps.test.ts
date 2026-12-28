import { expect, test } from 'vitest'
import { appFiles, appIdProblem, offlineFiles, suggestId, versionProblem } from '../src/apps'
import { TEMPLATES } from '../src/templates'

const icons = { app: new Uint8Array([1]), front: new Uint8Array([2]) }, text = (d: Uint8Array) => new TextDecoder().decode(d)
const make = (name: string, more = {}) => appFiles(TEMPLATES, { 'index.html': new Uint8Array([3]) }, icons, { name, id: 'com.testing.game', version: '1.2', build: 7, orientation: 'landscape', ...more })

test('app IDs follow the rules of both stores', () => {
  for (const ok of ['com.maya.coinisland', 'org.a.b2']) expect(appIdProblem(ok)).toBe('')
  for (const no of ['game', 'com.Maya.game', 'com.maya.2game', 'com..game', 'com.maya.', 'com.example.game', 'com.ma ya']) expect(appIdProblem(no)).not.toBe('')
  for (const name of ['Coin Island', '3D Räder!', '???', '火']) expect(appIdProblem(suggestId(name))).toBe('')
  expect(versionProblem('1.0.3')).toBe('')
  expect(versionProblem('1.0b')).not.toBe('')
})
test('names with special letters stay valid in every file', () => {
  const f = make('Tom & "Jo\'s" <World> 100%NAME%')
  expect(text(f['android/app/src/main/res/values/values.xml'])).toContain('>Tom &amp; \\&quot;Jo\\\'s\\&quot; &lt;World&gt; 100%NAME%<')
  expect(text(f['ios/Game.xcodeproj/project.pbxproj'])).toContain('INFOPLIST_KEY_CFBundleDisplayName = "Tom & \\"Jo\'s\\" <World> 100%NAME%";')
  expect(text(f['android/app/build.gradle'])).toContain('versionCode 7')
  expect(f['game/index.html'][0]).toBe(3)
})
test('no placeholder is left over', () => {
  for (const orientation of ['any', 'landscape', 'portrait']) for (const [k, v] of Object.entries(make('Game', { orientation }))) expect(text(v), k).not.toMatch(/%[A-Z_]+%/)
})
test('a website lists its files for playing offline', () => {
  const f = offlineFiles(['a.js'], 'Game', 'v1')
  expect(f['sw.js']).toContain('["./","a.js"]')
  expect(JSON.parse(f['manifest.json']).icons).toHaveLength(4)
})
