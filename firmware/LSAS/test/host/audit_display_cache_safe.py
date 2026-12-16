"""Audit linked ISR code for this app's DOUBLE_DIRECT/TRIPLE_PARTIAL modes.

This is a code-placement check, not a hardware/cache-off certification. Runtime
SDK checks still validate callback/context addresses; inspect data lifetimes.
The generic adapter's NONE-only LVGL flush-ready branch is not an app mode.
"""
from pathlib import Path
import json, re, subprocess, sys
from elftools.elf.elffile import ELFFile

path=Path(sys.argv[1]);objdump=sys.argv[2]
config=json.loads((path.parent/'config'/'sdkconfig.json').read_text())
for flag in ['LCD_DSI_ISR_CACHE_SAFE','DW_GDMA_ISR_IRAM_SAFE','DW_GDMA_OBJ_DRAM_SAFE']:
    assert config.get(flag), f'Required cache-safety option disabled: {flag}'
with path.open('rb') as file:
    elf=ELFFile(file)
    symbols={s.name:(s['st_value'],s['st_size'],s['st_shndx'])
             for s in elf.get_section_by_name('.symtab').iter_symbols() if s.name}
    sections={i:s.name for i,s in enumerate(elf.iter_sections())}

required=['dw_gdma_channel_default_isr','mipi_dsi_dma_trans_done_cb','mipi_dsi_bridge_isr_handler',
          'display_bridge_v9_on_mipi_color_trans_done',
          'display_bridge_v9_on_mipi_frame_buf_complete',
          'display_bridge_v9_handle_frame_buf_complete',
          'bridge_mode_uses_buf_switch_release',
          'bridge_mode_needs_submit_gated_frame_complete',
          'display_bridge_v9_signal_dummy_draw_event',
          'display_bridge_v9_get_notify_task','esp_lv_adapter_get_context']
for name in required:
    assert name in symbols, f'Missing ISR symbol: {name}; re-audit compiler/dependency changes'
    address,size,index=symbols[name]
    assert sections.get(index) in ('.iram0.text','.spm.text'), (name,hex(address),sections.get(index))

text=subprocess.check_output([objdump,'-d',str(path)],text=True)
calls={};current=None;indirect=set()
for line in text.splitlines():
    match=re.match(r'^([0-9a-f]+) <([^>]+)>:',line)
    if match:
        current=match[2];calls.setdefault(current,set());continue
    if not current or not re.search(r'\b(jalr?|j|jr)\s',line):continue
    target=re.search(r'\b([0-9a-f]{8}) <([^>]+)>',line)
    if target:
        name=target[2].split('+')[0]
        if name!=current:calls[current].add(name)
    elif re.search(r'\bjalr\s',line):indirect.add(current)

# These generic SDK branches are not executable in the audited ISR context:
# FreeRTOS gives a binary semaphore here, never a mutex. The two DW-GDMA
# esp_log calls guard null channel/list handles or incompatible transfer type;
# the DPI constructor creates live BLOCK_TRANSFER_LIST handles before the ISR.
# Invalid/freed hardware handles are outside this audit (not safe to log from
# cache-off ISR). Do not whitelist the generic esp_log path itself.
excluded_edges={('prvCopyDataToQueue','xTaskPriorityDisinherit'),
                ('dw_gdma_channel_enable_ctrl','esp_log'),
                ('dw_gdma_channel_use_link_list','esp_log')}
pending=required[:];visited=set();errors=[];parent={}
while pending:
    name=pending.pop()
    if name in visited:continue
    visited.add(name)
    # App never selects NONE, and adapter leaves DPI on_vsync unregistered.
    if name=='display_bridge_v9_handle_vsync':continue
    for callee in calls.get(name,()):
        if (name,callee) in excluded_edges:continue
        if callee not in symbols:
            errors.append((name,callee,'missing'));continue
        address,size,index=symbols[callee];section=sections.get(index)
        if section in ('.iram0.text','.spm.text') or 0x4fc00000<=address<0x4fd00000:
            if callee not in parent and callee not in required:parent[callee]=name
            pending.append(callee)
        else:errors.append((name,callee,hex(address),section))
for error in errors:
    trail=[error[0]]
    while trail[-1] in parent and parent[trail[-1]] not in trail:trail.append(parent[trail[-1]])
    print('Call path:', ' -> '.join(reversed(trail)), '->',error[1])
if errors: print('Logging predecessors:',sorted(n for n in visited if 'esp_log' in calls.get(n,())))
assert not errors, f'ISR call edges into cached/unknown code: {errors}'
print(f'Display ISR code-placement PASS: {len(required)} required symbols, {len(visited)} reachable symbols')
print('NONE-only handle_vsync branch excluded; indirect callback targets and data remain runtime/manual audit requirements')
print('Indirect-call functions in audited graph:',sorted(indirect & visited))
