#include "DS2TrackCatalog.h"

bool UDS2TrackCatalog::FindTrackById(FName TrackId, FDS2TrackDefinition& OutTrack) const
{
	if (TrackId.IsNone())
	{
		return false;
	}

	for (const FDS2TrackDefinition& Entry : Tracks)
	{
		if (Entry.TrackId == TrackId && Entry.IsValid())
		{
			OutTrack = Entry;
			return true;
		}
	}
	return false;
}

bool UDS2TrackCatalog::IsValidTrackId(FName TrackId) const
{
	FDS2TrackDefinition Ignored;
	return FindTrackById(TrackId, Ignored);
}

FName UDS2TrackCatalog::GetDefaultTrackId() const
{
	for (const FDS2TrackDefinition& Entry : Tracks)
	{
		if (Entry.IsValid())
		{
			return Entry.TrackId;
		}
	}
	return NAME_None;
}
