DefinitionBlock ("", "SSDT", 2, "DANA", "DANATEST", 1)
{
    Scope (\_SB)
    {
        Device (BAT0)
        {
            Name (_HID, EisaId ("PNP0C0A"))
            Name (_UID, 0)
            Name (STRT, Zero)
            Method (_STA, 0) { Return (0x1F) }
            Method (_BIF, 0) {
                Return (Package (13) { 0, 50000, 50000, 1, 12000, 5000, 2000, 1, 1,
                                        "Dana QA 50Wh", "001", "LION", "QEMU" })
            }
            Method (_BST, 0, Serialized) {
                If (LEqual (STRT, Zero)) { Store (Timer, STRT) }
                Divide (Subtract (Timer, STRT), 3000000, , Local0)
                If (LGreater (Local0, 40000)) { Store (40000, Local0) }
                Store (Package(4) {1, 12000, 45000, 12000}, Local2)
                Store (Subtract (45000, Local0), Index(Local2, 2))
                Return (Local2)
            }
        }
        Device (ACAD)
        {
            Name (_HID, "ACPI0003")
            Name (_UID, 0)
            Method (_PSR, 0) { Return (Zero) }
            Method (_STA, 0) { Return (0xF) }
        }
    }
}
