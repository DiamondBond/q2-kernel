# Q2 audio on V1.39

The [sound card](../module_driver/cs4308p/x2000_510_cs4308p_snd_card.c)
connects `ingenic-aic.1` to `4xcs43131.5-0031` over I²S. The card
directory is named `cs4308p`, but the codec it selects is the
[CS43131 driver](../module_driver/q2_cs43131/four_cs43131.c). The stock
loader selects I²C bus 5. The codec writes the left channel to addresses
`0x31` and `0x30`, the right to `0x32` and `0x33`.

## Controls

These request numbers come from the **V1.39** `codec_cs43131.ko` dispatch
table. The [supplied ioctl handler](../module_driver/q2_cs43131/four_cs43131.c#L721-L838)
gives the names and behaviour of the shared operations. The SDK lacks
Shanling's full set of ioctl definitions.

The control device is `/dev/shanling_dac`. Requests that read a value take
a pointer to a 32-bit word. A zero return alone cannot confirm that a
change took effect. The handler also returns zero for ignored values and
unknown requests.

| Request | Effect |
| --- | --- |
| `0xc0044d00` | Volume, left in bits 8–15 and right in bits 0–7. Both must be in 0–100. |
| `0xc0044d01` | Balance, −10 to +10. Negative attenuates right, positive attenuates left. |
| `0xc0044d04` | Clear the DSD flag and reapply the current sample rate. |
| `0xc0044d06` | V1.39 line-out flag, 0 or 1. This case is absent from the supplied handler. |
| `0xc0044d09` | Regulator control. The source uses `axp2101-aldo1`. |
| `0xc0044d0d` | Gain, 0 low or 1 high. |
| `0xc0044d19` | Filter, 0 fast, 1 slow, 2 low-latency fast, 3 low-latency slow. |
| `0xc0044d1a` | DAC power, 0 off or 1 on. |
| `0xc0044d1b` | Store the low byte as the DSD mode. Zero clears the flag. |
| `0xc0044d1c` | Output mode, 0 single-ended or 1 balanced in the source. |
| `0xc0044d1f` | Mute, 0 restore volume and schedule release, 1 mute, 2 fade then mute. |

For a cross-check, `codec_cs43131_ioctl` in V1.39 subtracts `0xc0044d00`
from the request and indexes the first 32 little-endian words in
`.rodata`. The default destination is `0x1e08`. The filter case at
`0x1b40` accepts only 0–3. The extra NOS case in
[`dac_set_filter`](../module_driver/q2_cs43131/four_cs43131.c#L423-L455)
is unreachable through this request. Shanling's comment mentions pops
and noise.

## Volume and gain

Both [101-entry volume tables](../module_driver/q2_cs43131/four_cs43131.c#L182-L210)
and both 33-entry register initialization tables match V1.39 byte for byte.
The low-gain path adds 12 to each channel after lookup. Balance adds two
per step to the attenuated channel. The driver caps the result at 255.

There are two relevant differences in V1.39's `dac_set_volume.part.0`
that depend on the stock flags `gloal_daccvp_flag` and `gloal_lineout`.

* With the DAC initialized, high gain and either input channel at 90 or
  above, stock enables the VCP line on PB02. It clears it at lower levels
  or on low gain. The supplied source requests the pin and sets it low
  but omits this switching logic.
* In high gain with both balanced output and the line-out flag selected,
  stock raises table values below 2 to 2 before applying balance. The
  supplied source lacks the line-out flag.

The table data alone cannot recreate the production volume behaviour.

## Clocking and mute timing

The sound card requests a master clock of 256 times the sample rate up
to 96 kHz, 128 times above 96 through 192 kHz and 64 times above 192 kHz.
The [rate switch](../module_driver/q2_cs43131/four_cs43131.c#L529-L621)
has explicit DoP branches at 176.4 and 352.8 kHz when the DSD flag is 1.
The advertised ALSA rate mask is broader than the switch cases.

In the supplied [mute path](../module_driver/q2_cs43131/four_cs43131.c#L459-L511),
unmute restores the saved levels and queues work with a 100 ms delay.
The worker checks `mute_status` before releasing PB10. An ioctl return
does not mean audio is already audible. The output mode change also
sleeps for 100 ms while muted before switching PB09.

## Diagnosing long waits

The [volume write](../module_driver/q2_cs43131/four_cs43131.c#L347-L371)
issues four register writes to each of four addresses. Each
[register write](../module_driver/q2_cs43131/four_cs43131.c#L264-L290)
sends five bytes and attempts the transfer up to five times. V1.39's
`soc_i2c.sh` sets bus 5 to 400,000 Hz. The [timeout calculation](../module_driver/soc/x2000/i2c/i2c.c#L732-L743)
divides the bus rate by 1,000 before computing the timeout. The
[write wait](../module_driver/soc/x2000/i2c/i2c.c#L859-L865) then requests
271 ms per attempt.

If every attempt times out, the requested waits for one volume restore
sum to **16 × 5 × 271 ms = 21.68 seconds** before tick rounding and reset
overhead. This is a failure scenario. A successful transfer can complete
immediately. To check whether it explains a stall, correlate its timestamps
with repeated `i2c5 write timeout(271 ms)` messages in the kernel log.
The ioctl handler and the powered codec's `hw_params` both take
`ioctl_mutex`, so a caller can also be waiting for another operation.
