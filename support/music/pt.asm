        xdef    _PtInstallCIA
        xdef    _PtRemoveCIA
        xdef    _PtInit
        xdef    _PtEnd
        xdef    _PtData
        xdef    _PtEnable
        xdef    _PtE8Trigger

        section '.text',code

_PtData         set     mt_data+mt_chan1
_PtEnable       set     _mt_Enable
_PtE8Trigger    set     _mt_E8Trigger

_PtInstallCIA:
        movem.l d2-d7/a2-a6,-(sp)
        st.b    d0
        move.l  _ExcVecBase,a0
        lea     $dff000,a6
        jsr     _mt_install_cia
        movem.l (sp)+,d2-d7/a2-a6
        rts

_PtRemoveCIA:
        movem.l d2-d7/a2-a6,-(sp)
        lea     $dff000,a6
        jsr     _mt_remove_cia
        movem.l (sp)+,d2-d7/a2-a6
        rts

_PtInit:
        movem.l d2-d7/a2-a6,-(sp)
        lea     $dff000,a6
        jsr     _mt_init
        movem.l (sp)+,d2-d7/a2-a6
        rts

_PtEnd:
        movem.l d2-d7/a2-a6,-(sp)
        lea     $dff000,a6
        jsr     _mt_end
        movem.l (sp)+,d2-d7/a2-a6
        rts

        xdef    _PtMasterVol
        xdef    _PtChannelMask

; `_mt_mastervol` / `_mt_channelmask` usan A6=$dff000 (registros de Paula). Los wrappers
; fijan A6 y salvan los registros callee-saved como `_PtInit`; sin esto el llamador C pasaba
; su propio A6 al playroutine y corrompia memoria/stack.
_PtMasterVol:
        movem.l d2-d7/a2-a6,-(sp)
        lea     $dff000,a6
        jsr     _mt_mastervol
        movem.l (sp)+,d2-d7/a2-a6
        rts

_PtChannelMask:
        movem.l d2-d7/a2-a6,-(sp)
        lea     $dff000,a6
        jsr     _mt_channelmask
        movem.l (sp)+,d2-d7/a2-a6
        rts

        section '.text.ptplayer',code

        include 'ptplayer.i'

        xdef    _PtGetPos
        xdef    _PtGetPeriod
        xdef    _PtGetPeriodCh

; Devuelve en D0 la fila actual (mt_PatternPos) y en D1 el patrón (mt_SongPos),
; para diagnosticar si la música avanza (o se queda en un tono fijo).
_PtGetPos:
        lea     mt_data(pc),a0
        move.w  mt_PatternPos(a0),d0
        moveq   #0,d1
        move.b  mt_SongPos(a0),d1
        rts

; Devuelve en D0 el período actual del canal 2 (AUD1, la melodía; mt_chan2+n_period),
; para diagnosticar si el tono cambia al avanzar la melodía.
_PtGetPeriod:
        lea     mt_data(pc),a0
        move.w  n_sizeof+n_period(a0),d0
        rts

; Devuelve en D0 el período del canal indicado en D0 (0=canal 1/AUD0 ...
; 3=canal 4/AUD3). Permite diagnosticar cada voz de una pieza polifónica.
_PtGetPeriodCh:
        lea     mt_data(pc),a0
        mulu    #n_sizeof,d0
        adda.w  d0,a0
        move.w  n_period(a0),d0
        rts
