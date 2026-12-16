// Presentation-only transform. Georeferenced paths, viewBox and metadata stay exact.
module.exports=function quiet(svg){const colors={'#183d3e':'#101b23','#0c3147':'#12232e','#386365':'#7e929d','#46605c':'#263d48','#496a77':'#4c626e','#82928b':'#a1adb1','#a4bdc7':'#a8b5bc','#57a7b8':'#74a7b6'};return svg.replace(/#[0-9a-f]{6}/gi,c=>colors[c.toLowerCase()]||c);};
