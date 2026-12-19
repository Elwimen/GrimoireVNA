// GrimoireVNA Renode model. GPLv3 or later (see LICENSE); uses the Renode API (MIT).
//
// STM32F303 embedded flash interface (RM0316 section 4). Registers: ACR (latency, prefetch),
// KEYR (unlock with 45670123h, CDEF89ABh), OPTKEYR, SR (BSY, PGERR, WRPRTERR, EOP), CR (PG, PER,
// MER, STRT, LOCK, EOPIE), AR, OBR, WRPR. Page erase (2 KB pages) and mass erase fill the
// flash with FFh. Half-word programming is done by the CPU writing the flash memory directly
// while CR.PG is set; the memory model takes the write, so the controller only reports EOP.
//
using Antmicro.Renode.Core;
using Antmicro.Renode.Core.Structure.Registers;
using Antmicro.Renode.Logging;
using Antmicro.Renode.Peripherals.Bus;
using Antmicro.Renode.Peripherals.Memory;

namespace Antmicro.Renode.Peripherals.MTD
{
    public class STM32F3_Flash : BasicDoubleWordPeripheral, IKnownSize
    {
        public STM32F3_Flash(IMachine machine, MappedMemory flash) : base(machine)
        {
            this.flash = flash;

            Registers.ACR.Define(this, 0x00000030)
                .WithValueField(0, 3, name: "LATENCY")
                .WithFlag(3, name: "HLFCYA")
                .WithFlag(4, name: "PRFTBE")
                .WithFlag(5, FieldMode.Read, valueProviderCallback: _ => true, name: "PRFTBS")
                .WithReservedBits(6, 26);

            Registers.KEYR.Define(this)
                .WithValueField(0, 32, FieldMode.Write, writeCallback: (_, v) => Key((uint)v), name: "FKEYR");

            Registers.OPTKEYR.Define(this)
                .WithValueField(0, 32, FieldMode.Write, name: "OPTKEYR");

            Registers.SR.Define(this)
                .WithFlag(0, FieldMode.Read, valueProviderCallback: _ => false, name: "BSY")
                .WithReservedBits(1, 1)
                .WithFlag(2, out pgErr, FieldMode.Read | FieldMode.WriteOneToClear, name: "PGERR")
                .WithReservedBits(3, 1)
                .WithFlag(4, out wrprtErr, FieldMode.Read | FieldMode.WriteOneToClear, name: "WRPRTERR")
                .WithFlag(5, out eop, FieldMode.Read | FieldMode.WriteOneToClear, name: "EOP")
                .WithReservedBits(6, 26);

            Registers.CR.Define(this, 0x00000080)
                .WithFlag(0, out pg, name: "PG", writeCallback: (_, v) => { if(v) { CheckUnlocked("PG"); eop.Value = true; } })
                .WithFlag(1, out per, name: "PER")
                .WithFlag(2, out mer, name: "MER")
                .WithReservedBits(3, 1)
                .WithFlag(4, name: "OPTPG")
                .WithFlag(5, name: "OPTER")
                .WithFlag(6, FieldMode.Read | FieldMode.Set, name: "STRT", valueProviderCallback: _ => false, writeCallback: (_, v) => { if(v) { Start(); } })
                .WithFlag(7, out locked, FieldMode.Read | FieldMode.Set, name: "LOCK")
                .WithReservedBits(8, 1)
                .WithFlag(9, name: "OPTWRE")
                .WithFlag(10, name: "ERRIE")
                .WithReservedBits(11, 1)
                .WithFlag(12, name: "EOPIE")
                .WithFlag(13, name: "OBL_LAUNCH")
                .WithReservedBits(14, 18);

            Registers.AR.Define(this)
                .WithValueField(0, 32, out address, FieldMode.Write, name: "FAR");

            Registers.OBR.Define(this, 0x00FF0000).WithValueField(0, 32, FieldMode.Read, name: "OBR");
            Registers.WRPR.Define(this, 0xFFFFFFFF).WithValueField(0, 32, FieldMode.Read, name: "WRPR");
        }

        public override void Reset()
        {
            base.Reset();
            keyStep = 0;
        }

        public long Size => 0x400;

        private void Key(uint value)
        {
            if(keyStep == 0 && value == Key1) { keyStep = 1; return; }
            if(keyStep == 1 && value == Key2) { keyStep = 0; locked.Value = false; return; }
            // a wrong sequence locks the interface until the next reset, as on the chip
            this.Log(LogLevel.Warning, "Wrong flash key 0x{0:X8}", value);
            keyStep = 0;
        }

        private void CheckUnlocked(string what)
        {
            if(locked.Value) { this.Log(LogLevel.Warning, "{0} while the flash interface is locked", what); wrprtErr.Value = true; }
        }

        private void Start()
        {
            CheckUnlocked("STRT");
            if(locked.Value) { return; }
            if(mer.Value)
            {
                Fill(0, flash.Size);
            }
            else if(per.Value)
            {
                var offset = ((long)address.Value - FlashBase) & ~(PageSize - 1);
                if(offset < 0 || offset >= flash.Size)
                {
                    this.Log(LogLevel.Warning, "Page erase outside the flash: 0x{0:X8}", address.Value);
                    return;
                }
                Fill(offset, PageSize);
            }
            eop.Value = true;
        }

        private void Fill(long offset, long length)
        {
            var ff = new byte[length];
            for(var i = 0; i < ff.Length; i++) { ff[i] = 0xFF; }
            flash.WriteBytes(offset, ff, 0, ff.Length);
        }

        private readonly MappedMemory flash;
        private int keyStep;
        private IFlagRegisterField pgErr, wrprtErr, eop, pg, per, mer, locked;
        private IValueRegisterField address;

        private const uint Key1 = 0x45670123;
        private const uint Key2 = 0xCDEF89AB;
        private const long FlashBase = 0x08000000;
        private const long PageSize = 0x800;

        private enum Registers
        {
            ACR = 0x00, KEYR = 0x04, OPTKEYR = 0x08, SR = 0x0C, CR = 0x10, AR = 0x14, OBR = 0x1C, WRPR = 0x20,
        }
    }
}
