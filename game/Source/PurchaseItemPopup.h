#pragma once

#include "GJStoreItem.h"
#include "PopupLayer.h"

// GD PurchaseItemDelegate: told after a successful purchase
class PurchaseItemPopupDelegate
{
public:
	virtual ~PurchaseItemPopupDelegate() = default;
	virtual void didPurchaseItem(const GJStoreItem* item) = 0;
};

// GD 2.2091 PurchaseItemPopup (create 0x3b4f40, init 0x3b5040): "Buy Item", the item, its price, Cancel / Buy.
class PurchaseItemPopup : public PopupLayer
{
public:
	static PurchaseItemPopup* create(const GJStoreItem* item);

	PurchaseItemPopupDelegate* _delegate = nullptr;   // m_delegate

private:
	bool init(const GJStoreItem* item);
	void onPurchase();   // 0x3b5ef0

	GJStoreItem _item;   // m_storeItem
};
