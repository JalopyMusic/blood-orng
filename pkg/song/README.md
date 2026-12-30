# Finished painters for songs, waves and steps

Plain functions on a canvas of `orng.draw`, for `orng.field`. Copy this folder
into your project and change what you like: positions, hands and saved songs stay
in the packages below. To change everything at once, change the `Look`.

```blood
let c = orng.draw.canvas(mut rgb, width, height, scale, left, top, right, bottom) // the surface call
orng.song.song(mut c, orng.song.NIGHT, f, clips[..], seen[..], chosen, held, now, 4.0, color, words)
orng.song.ruler(mut c, look, area, f.x, 1, 4.0, (from, to), now)
```

- `song` rows, grid lines, clips that are silent, sounding, chosen or held, and the
  playhead. Names are whole or absent, slide along at the edge, step out from
  under other clips, and stand in front of the playhead. With waves or notes inside: `under`, paint into its rooms, `over`.
- `header` with name, place in the song and what is chosen; `slider` with its value in
  words, `zoom_area` and `at_slider` for the hand.
- `ruler`, `track` with a mark or a real meter, `thumb`, `overview` of a whole song
  with `window` and `at_window` for the hand.
- `steps` and `step` for grids of any size, velocity as height. `wave` and `notes`.

Six looks are ready: NIGHT, PAPER, POSTER, PRINT, ENAMEL and CREAM. A `Look` is colors,
sizes and three numbers: `depth` for raised or flat, `edge` for outlines, `rest` for
how quiet a silent clip is. `Look.hue` colors groups of tracks.

A painter touches no pixel outside the canvas's rectangle, and a part painted again
equals the whole picture painted again. The tests hold every painter to that, at
one, one and a half and two pixels per point, and every word on a clip to a
contrast of 4.5.
