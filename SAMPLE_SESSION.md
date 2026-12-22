# Sample console session

Captured from the UART console, split by command.

## Turn the sleep indication LED on and off

```text
> led on
Sleep LED: ON
> led off
Sleep LED: OFF
```

## Show the status

The RAM buffer is full here. The next sample triggers an automatic flush to Flash.

```text
> status
Time: 2026-12-22 15:37:02
T: 17.93 C | P: 1018.51 hPa | H: 49.26 % | log: ON
RAM buf: 64/64 used (0 free) | Flash: 1482/8192 used (6710 free)
```

## Turn logging off and on

```text
> log off
Logging: OFF
> log on
Logging: ON
```

## Print the last records

`dump` reads only from Flash. Samples still in the RAM buffer are not shown.

```text
> dump 3
Dumping 3 records (1544..1546 of 1546):
[1544] 2026-12-22 15:37:00 | T=17.93 C | P=1018.51 hPa | H=48.82 %
[1545] 2026-12-22 15:37:01 | T=17.94 C | P=1018.55 hPa | H=48.82 %
[1546] 2026-12-22 15:37:02 | T=17.93 C | P=1018.50 hPa | H=49.26 %
```

## Flush the RAM buffer to Flash

Sampling continues between the commands, so `flush` writes a few more records than the first `status` shows, and the buffer is already filling again by the second one.

```text
> status
Time: 2026-12-22 15:37:35
T: 17.94 C | P: 1018.42 hPa | H: 49.39 % | log: ON
RAM buf: 30/64 used (34 free) | Flash: 1546/8192 used (6646 free)
> flush
Flushed 33 records (1579/8192 in Flash)
> status
Time: 2026-12-22 15:37:40
T: 17.95 C | P: 1018.49 hPa | H: 49.33 % | log: ON
RAM buf: 2/64 used (62 free) | Flash: 1579/8192 used (6613 free)
```

## Erase the log

```text
> erase
Flash log erased (0/8192)
```
