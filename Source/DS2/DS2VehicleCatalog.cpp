#include "DS2VehicleCatalog.h"

bool UDS2VehicleCatalog::FindVehicleById(FName VehicleId, FDS2VehicleDefinition& OutVehicle) const
{
	if (VehicleId.IsNone())
	{
		return false;
	}

	for (const FDS2VehicleDefinition& Entry : Vehicles)
	{
		if (Entry.VehicleId == VehicleId && Entry.IsValid())
		{
			OutVehicle = Entry;
			return true;
		}
	}
	return false;
}

bool UDS2VehicleCatalog::IsValidVehicleId(FName VehicleId) const
{
	FDS2VehicleDefinition Ignored;
	return FindVehicleById(VehicleId, Ignored);
}

FName UDS2VehicleCatalog::GetDefaultVehicleId() const
{
	for (const FDS2VehicleDefinition& Entry : Vehicles)
	{
		if (Entry.IsValid())
		{
			return Entry.VehicleId;
		}
	}
	return NAME_None;
}
